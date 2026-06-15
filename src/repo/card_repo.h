#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace asys {

enum class CardType : int {
  kClassic = 0,
  kDesfireEv1 = 1,
  kDesfireEv2 = 2,
};

struct CardRow {
  std::vector<uint8_t> uid;      // BLOB key
  CardType type = CardType::kClassic;
  uint32_t format_ver = 1;
  std::vector<uint8_t> key_a_enc;  // optional, wrapped
  std::vector<uint8_t> key_b_enc;  // optional, wrapped
  std::vector<uint8_t> card_hash;  // optional (can be empty)
};

// Minimal card info for listing (saves RAM)
struct CardListEntry {
  std::vector<uint8_t> uid;
  CardType type;
};

class Db;  // forward

class CardRepo {
 public:
  explicit CardRepo(Db& db) : db_(db) {}

  bool Upsert(const CardRow& c);
  bool GetByUid(const uint8_t* uid, size_t len, CardRow& out);
  bool Exists(const uint8_t* uid, size_t len);
  bool Remove(const uint8_t* uid, size_t len);
  bool DeleteAll();  // Full sync: wipe all cards (CASCADE removes permissions too)

  // For listing/managing cards
  std::vector<CardListEntry> GetAllMinimal();
  int Count();

 private:
  Db& db_;
};

}  // namespace asys
