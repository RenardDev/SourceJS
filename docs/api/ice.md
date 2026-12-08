# `ice`

ICE (Information Concealment Engine) encryption for binary formats that use raw ICE blocks. The module is implemented in JavaScript and is independent of the loaded game and SDK.

```js
const { BLOCK_SIZE, EncryptBlock, DecryptBlock, Encrypt, Decrypt } = require("ice");

const Key = Uint8Array.of(0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF);
const Plaintext = Uint8Array.of(0xDE, 0xAD, 0xBE, 0xEF, 0x01, 0x23, 0x45, 0x67, 0x55);
const Block = Plaintext.subarray(0, BLOCK_SIZE);

const EncryptedBlock = EncryptBlock(Block, Key);
const RecoveredBlock = DecryptBlock(EncryptedBlock, Key);

// The final byte (0x55) is copied unchanged.
const Ciphertext = Encrypt(Plaintext, Key);
const Recovered = Decrypt(Ciphertext, Key);
```

| Export | Contract |
| --- | --- |
| `BLOCK_SIZE` | `8` bytes. |
| `EncryptBlock(Block, Key, nLevel = 1)` | Encrypts exactly one 8-byte block. |
| `DecryptBlock(Block, Key, nLevel = 1)` | Decrypts exactly one 8-byte block. |
| `Encrypt(Data, Key, nLevel = 1)` | Encrypts all complete blocks and copies any trailing bytes unchanged. |
| `Decrypt(Data, Key, nLevel = 1)` | Decrypts all complete blocks and copies any trailing bytes unchanged. |

The data and key can each be an `ArrayBuffer` or a view over one, such as a `Uint8Array` or `DataView`. Only the view's own byte range is used. All functions return a new `Uint8Array` of the same length without modifying either input. With `Encrypt()` and `Decrypt()`, inputs shorter than one block are copied as-is, and empty input returns an empty array after validating the key.

`nLevel` must be a non-negative safe integer Number. Level `0` selects Thin-ICE with an 8-byte key and 8 rounds. Level `1` is the default and uses an 8-byte key and 16 rounds. Higher levels require exactly `8 * nLevel` key bytes and use `16 * nLevel` rounds.

The module processes blocks independently and does not add padding, an IV, or an authentication tag. Decrypting with the wrong key returns bytes of the same length; the module cannot detect a mismatch.
