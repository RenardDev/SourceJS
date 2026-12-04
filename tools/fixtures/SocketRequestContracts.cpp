
// General
#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#include <Windows.h>
#else
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#if defined(__linux__)
#include <sys/eventfd.h>
#endif
#include <sys/socket.h>
#include <unistd.h>
#endif

// C++
#include <cerrno>
#include <cstdint>
#include <cstdio>

// STL
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <latch>
#include <limits>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

namespace {
@SOCKET_CORE@
	void Require(const bool bCondition, char const* const pszMessage) {
		if (!bCondition) {
			throw std::runtime_error(pszMessage);
		}
	}

	std::size_t Receive(SocketConnectionRecord& Connection, char* const pchBytes, const std::size_t unByteCount, SocketRequest const& Request) {
		SocketConnectionOperation Operation = Connection;
		std::unique_lock<std::timed_mutex> Lock = LockSocketDirection(Connection.m_ReceiveMutex, Request);
#if defined(_WIN32)
		WSABUF Buffer {};
		Buffer.buf = pchBytes;
		Buffer.len = static_cast<ULONG>(unByteCount);
		return TransferNativeSocketBuffer(Connection, Operation.m_hSocket, Buffer, true, Request);
#else
		return TransferNativeSocketBytes(Operation.m_hSocket, nullptr, pchBytes, unByteCount, Request);
#endif
	}

#if defined(__linux__)
	void VerifyCancellationDescriptorLifecycle() {
		int nDescriptor = kInvalidSocketCancellationDescriptor;
		{
			SocketRequest Request("fixture", 0);
			Require(Request.m_nCancellationDescriptor.load() == kInvalidSocketCancellationDescriptor, "a new request must not allocate a cancellation descriptor");
			Require(Request.GetDeadlineWaitMilliseconds() == -1, "an unlimited request must wait without a periodic timeout");
			nDescriptor = Request.OpenCancellationDescriptor();
			Require(nDescriptor != kInvalidSocketCancellationDescriptor, "eventfd allocation failed");
			const int nDescriptorFlags = fcntl(nDescriptor, F_GETFD);
			Require((nDescriptorFlags >= 0) && ((nDescriptorFlags & FD_CLOEXEC) != 0), "the cancellation descriptor must not leak across exec");
			Require(Request.OpenCancellationDescriptor() == nDescriptor, "one request must reuse its cancellation descriptor");

			pollfd Descriptor { nDescriptor, POLLIN, 0 };
			Require(poll(&Descriptor, 1, 0) == 0, "an uncancelled request must not wake its worker");
			Require(Request.Cancel() && !Request.Cancel(), "cancellation must be accepted once");
			Require((poll(&Descriptor, 1, 0) == 1) && ((Descriptor.revents & POLLIN) != 0), "cancellation before poll must leave a pending wake");
		}

		const int nDescriptorFlags = fcntl(nDescriptor, F_GETFD);
		const int nError = errno;
		Require((nDescriptorFlags == -1) && (nError == EBADF), "request destruction must close its cancellation descriptor");
	}
#endif

	void RunSocketChecks() {
		SocketConnectionRecord Listener {};
#if defined(_WIN32)
		WSADATA WinsockData {};
		Require(WSAStartup(MAKEWORD(2, 2), &WinsockData) == 0, "WSAStartup failed");
		Listener.m_bWinsockInitialized = true;
#endif
		Listener.m_hSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		Require(Listener.m_hSocket != kInvalidNativeSocketHandle, "listener socket failed");
		sockaddr_in Address {};
		Address.sin_family = AF_INET;
		Address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		Require(bind(Listener.m_hSocket, reinterpret_cast<sockaddr*>(&Address), sizeof(Address)) == 0, "loopback bind failed");
		Require(listen(Listener.m_hSocket, 1) == 0, "loopback listen failed");
		NativeSocketLength nAddressLength = sizeof(Address);
		Require(getsockname(Listener.m_hSocket, reinterpret_cast<sockaddr*>(&Address), &nAddressLength) == 0, "getsockname failed");

		SocketConnectionRecord Connection {};
		SocketRequest ConnectRequest("fixture", 2000);
		ConnectNativeSocket(Connection, "127.0.0.1", ntohs(Address.sin_port), ConnectRequest);
		Require(!ConnectRequest.Cancel(), "a connected request cannot be cancelled");
		SocketConnectionRecord Peer {};
		Peer.m_hSocket = accept(Listener.m_hSocket, nullptr, nullptr);
		Require(Peer.m_hSocket != kInvalidNativeSocketHandle, "accept failed");

		char arrBytes[2] {};
		SocketRequest TimeoutRequest("fixture", 60);
		bool bTimedOut = false;
		try {
			Receive(Connection, arrBytes, sizeof(arrBytes), TimeoutRequest);
		} catch (std::runtime_error const& Error) {
			bTimedOut = std::string_view(Error.what()).find("timed out") != std::string_view::npos;
		}

		Require(bTimedOut, "an idle read did not time out");
		SocketRequest CancelRequest("fixture", 0);
		std::latch Started(1);
		bool bCancelled = false;
		std::jthread Worker([&] {
			Started.count_down();
			try {
				Receive(Connection, arrBytes, sizeof(arrBytes), CancelRequest);
			} catch (std::runtime_error const& Error) {
				bCancelled = std::string_view(Error.what()).find("cancelled") != std::string_view::npos;
			}
		});
		Started.wait();
#if defined(__linux__)
		std::chrono::steady_clock::time_point const Deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
		while ((CancelRequest.m_nCancellationDescriptor.load() == kInvalidSocketCancellationDescriptor) && (std::chrono::steady_clock::now() < Deadline)) {
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}

		const bool bWaitingWithDescriptor = CancelRequest.m_nCancellationDescriptor.load() != kInvalidSocketCancellationDescriptor;
#else
		std::this_thread::sleep_for(std::chrono::milliseconds(60));
#endif
		const bool bAccepted = CancelRequest.Cancel();
		Worker.join();
		Require(bAccepted, "pending read did not accept cancellation");
#if defined(__linux__)
		Require(bWaitingWithDescriptor, "the read did not publish a cancellation descriptor while waiting");
#endif

		Require(bCancelled && !CancelRequest.Cancel(), "read did not observe a single cancellation");

		constexpr char kByte = 'Z';
		Require(send(Peer.m_hSocket, &kByte, 1, 0) == 1, "loopback send failed");
		SocketRequest VerifyRequest("fixture", 2000);
		Require((Receive(Connection, arrBytes, sizeof(arrBytes), VerifyRequest) == 1) && (arrBytes[0] == kByte), "connection was not reusable after timeout/cancellation");
		Require(CloseSocketConnection(Connection), "close failed");
	}
} // namespace

int main() try {
#if defined(__linux__)
	VerifyCancellationDescriptorLifecycle();
#endif
	RunSocketChecks();
	std::puts("Native loopback socket timeout, cancellation, and connection reuse passed.");
	return 0;
} catch (std::exception const& Error) {
	std::fputs(Error.what(), stderr);
	return 1;
}
