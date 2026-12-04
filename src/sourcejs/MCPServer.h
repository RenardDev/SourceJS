#pragma once

#ifndef _SOURCEJSMCPSERVER_H_
#define _SOURCEJSMCPSERVER_H_

// C++
#include <cstdint>

// STL
#include <functional>
#include <memory>
#include <span>
#include <string>

// ================================================================
// MCPServer
// ================================================================

namespace SourceJS {

	class EngineInterfaces;

	class MCPServer {
	public:
		using DynamicToolCallback = std::function<std::string(std::string const&)>;

		MCPServer();
		~MCPServer();

		MCPServer(MCPServer const&) = delete;
		MCPServer& operator=(MCPServer const&) = delete;

	public:
		// Run on the game thread. The engine interfaces are borrowed until Shutdown().
		void Initialize(EngineInterfaces* const pEngineInterfaces) noexcept;
		void Shutdown() noexcept;

		// Registration, removal and callback execution are confined to the game thread.
		// Callbacks receive JSON arguments, return JSON text, and may unregister their own tools.
		bool RegisterDynamicTool(std::string const& strOwner, std::string const& strName, std::string const& strDescription, std::string const& strInputSchema, std::string const& strOutputSchema, std::string const& strRequiredScope, const bool bReadOnly, DynamicToolCallback Callback);
		bool RegisterExtensionDynamicTool(std::string const& strOwner, std::string const& strName, std::string const& strDescription, std::string const& strInputSchema, std::string const& strOutputSchema, std::string const& strRequiredScope, const bool bReadOnly, DynamicToolCallback Callback);
		void UnregisterDynamicTools(std::string const& strOwner) noexcept;

		void NotifyResourceUpdated(std::string const& strURI) noexcept;

		// Engine requests and server console commands run on the game thread.
		void Advance() noexcept;
		void DispatchCommand(std::span<std::string const> spnArguments);

		bool IsEnabled() const noexcept;
		bool IsPublic() const noexcept;
		std::uint16_t GetPort() const noexcept;
		std::string GetBindAddress() const;
		std::string GetLastError() const;

	private:
		class Impl;
		std::unique_ptr<Impl> m_pImpl;
	};

} // namespace SourceJS

#endif // _SOURCEJSMCPSERVER_H_
