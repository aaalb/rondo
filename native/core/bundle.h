// Rondo's update bundle (private/native-plan.md, "Updates and packaging"): the binary, its libraries,
// fonts, tables and the dashboard's page, as one file, rondo-<version>.rondo:
//
//   "RONDOB1\n"   8 bytes
//   signature    64 bytes, Ed25519 over the SHA-256 of what follows (the key's public half is below;
//                its private half never leaves the release machine)
//   .tar.gz      the files, with VERSION holding the version
//
// An update unpacks into <data>/<version>; <data>/current names it, and /system/rondo/start runs it,
// falling back to the firmware's own copy after three crashes in a row.
#pragma once
#include <stdint.h>

#include <string>

namespace rondo::bundle {

// The bundle key's public half (tools/native/bundle.sh signs with the private one)
constexpr uint8_t kPublicKey[32] = {0xa1, 0x4c, 0x95, 0xcf, 0x53, 0xac, 0xaa, 0x7f, 0xb3, 0x9d, 0x58, 0x45, 0x69, 0xf6, 0xb9, 0xc0, 0xec, 0x87, 0xae, 0x5d, 0x45, 0xe1, 0xed, 0x78, 0xb2, 0xaa, 0x77, 0x83, 0x58, 0x6e, 0xba, 0x54};  // this build's own key (multi-artist), not the official one

constexpr size_t kHeader = 8 + 64;

// Whether the file is a bundle signed with the key
bool verify(const std::string& file, std::string& why);
// Verified, unpacked into <dataDir>/<version> (its VERSION), and named in <dataDir>/current: Rondo
// runs it from its next start. Older versions are removed, but for the one that ran last.
bool install(const std::string& file, const std::string& dataDir, std::string& version, std::string& why);

}  // namespace rondo::bundle
