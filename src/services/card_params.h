#pragma once
#include <cstdint>

namespace asys {

// --- MIFARE Classic ---
// TODO: Classic 4K support. SAK=0x18 is already detected (kMifareClassic4K
// in TagType, info.is_classic() returns true). To support 4K end-to-end:
//   - Replace CLASSIC_SECTOR_COUNT with a per-card lookup based on TagType
//     (1K=16 sectors of 4 blocks; 4K=32 sectors of 4 blocks + 8 sectors of 16).
//   - Update ClassicEnroller, DevMenuScreen dump, FactoryReset, and sig
//     verify to iterate the right number of sectors and handle the variable
//     block-per-sector layout in sectors 32..39 (each has 16 data blocks).
//   - Decide whether the signature still lives in sector 1 (same as 1K) or
//     moves — sector 1 layout is identical between 1K and 4K, so leaving it
//     is the natural choice.
static constexpr uint8_t CLASSIC_SECTOR_COUNT  = 16;  // 1K card

// Signature layout: 32-byte ECDSA secp128r1 sig in sector 1 (2 blocks).
// Block 2 reserved for future encrypted counter.
static constexpr uint8_t CLASSIC_SIG_LEN       = 32;
static constexpr uint8_t CLASSIC_SIG_SECTOR    = 1;
static constexpr uint8_t CLASSIC_SIG_BLOCK_REL = 0;

// --- DESFire ---
static constexpr uint32_t DESFIRE_APP_ID    = 0x000001;
static constexpr uint8_t  DESFIRE_FILE_ID   = 0;
static constexpr uint8_t  DESFIRE_FILE_SIZE = 64;

} // namespace asys
