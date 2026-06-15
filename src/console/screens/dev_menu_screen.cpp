#ifdef ENABLE_DEV_MENU

#include "console/screens/dev_menu_screen.h"

#include <cstring>
#include <string>

#include "hal/pn532_wrapper.h"
#include "services/card_params.h"
#include "util/card_crypto.h"
#include "util/crypto.h"
#include "util/key_store.h"

namespace asys::console {

namespace {

void RenderMenu(ConsoleIO& io) {
  io.Print(
      "\n== Dev ==\n"
      "1) Print Keys\n"
      "2) Diversification test\n"
      "3) Card Dump\n"
      "b) Back\n"
      "> ");
}

constexpr uint8_t kFactoryKey[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

// Try auth on `block` walking the key fallback chain. Returns the key label
// that succeeded ("div A" / "div B" / "factory A" / "factory B"), or nullptr.
// Reselects between attempts — PN532 auth state must be reset after a failure
// or all subsequent auths fail. See classic_enroll.cpp Reselect().
const char* TryAuthSector(Classic& cls,
                          const uint8_t* div_key, bool has_div,
                          const uint8_t* uid, uint8_t uid_len,
                          uint8_t sector, uint8_t block) {
  uint8_t kd_a[6], kd_b[6];
  const bool div_ok =
      has_div &&
      card_crypto::DiversifyClassic(div_key, uid, uid_len, sector, 0, kd_a) &&
      card_crypto::DiversifyClassic(div_key, uid, uid_len, sector, 1, kd_b);

  struct Attempt { char type; const uint8_t* key; const char* label; bool enabled; };
  const Attempt attempts[4] = {
    { 'A', kd_a,        "div A",     div_ok },
    { 'B', kd_b,        "div B",     div_ok },
    { 'A', kFactoryKey, "factory A", true   },
    { 'B', kFactoryKey, "factory B", true   },
  };

  for (const auto& a : attempts) {
    if (!a.enabled) continue;
    if (cls.AuthenticateDataBlock(block, a.type, a.key, uid, uid_len)) {
      return a.label;
    }
    cls.DeselectCard();
    if (!cls.SelectCard()) return nullptr;
  }
  return nullptr;
}

}  // namespace

void DevMenuScreen::OnEnter(ConsoleIO& io, ConsoleContext&) {
  RenderMenu(io);
}

ScreenAction DevMenuScreen::OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) {
  if (waiting_for_card_) {
    if (line == "b" || line == "B") {
      waiting_for_card_ = false;
      dump_mode_ = false;
      RenderMenu(io);
      return ScreenAction::Stay();
    }
    io.Print(".");
    return ScreenAction::Stay();
  }

  if (line.empty()) { io.Print("> "); return ScreenAction::Stay(); }

  switch (line[0]) {
    case '1': {
      io.Println("\n-- System Keys --");

      if (!ctx.key_store) {
        io.Println("[ERR] KeyStore unavailable");
        RenderMenu(io);
        return ScreenAction::Stay();
      }

      auto* ks = ctx.key_store;
      uint8_t k16[16], k32[32], k65[65];
      uint8_t ver;

      io.Printf("  cls_div_key:   %s\n", ks->HasClassicDivKey() && ks->GetClassicDivKey(k16)
                ? crypto::ToHex(k16, 16).c_str() : "---");
      io.Printf("  ul_div_key:    %s\n", ks->HasUlDivKey() && ks->GetUlDivKey(k16)
                ? crypto::ToHex(k16, 16).c_str() : "---");
      io.Printf("  df_app_key:    %s\n", ks->HasDfAppDivKey() && ks->GetDfAppDivKey(k16)
                ? crypto::ToHex(k16, 16).c_str() : "---");
      io.Printf("  df_app_key_p:  %s\n", ks->HasDfAppDivKeyPrev() && ks->GetDfAppDivKeyPrev(k16)
                ? crypto::ToHex(k16, 16).c_str() : "---");
      io.Printf("  df_app_ver:    %s\n", ks->GetDfAppKeyVersion(&ver)
                ? std::to_string(ver).c_str() : "---");
      io.Printf("  df_picc_div:   %s\n", ks->HasDfPiccDivKey() && ks->GetDfPiccDivKey(k16)
                ? crypto::ToHex(k16, 16).c_str() : "---");
      io.Printf("  df_picc_div_p: %s\n", ks->HasDfPiccDivKeyPrev() && ks->GetDfPiccDivKeyPrev(k16)
                ? crypto::ToHex(k16, 16).c_str() : "---");
      io.Printf("  df_picc_ver:   %s\n", ks->GetDfPiccKeyVersion(&ver)
                ? std::to_string(ver).c_str() : "---");
      io.Printf("  cls_sign_priv: %s\n", ks->GetClassicSignPriv(k16)
                ? crypto::ToHex(k16, 16).c_str() : "---");
      io.Printf("  cls_sign_pub:  %s\n", ks->GetClassicSignPub(k32)
                ? crypto::ToHex(k32, 32).c_str() : "---");
      io.Printf("  sign_priv:     %s\n", ks->GetSigningPriv(k32)
                ? crypto::ToHex(k32, 32).c_str() : "---");
      io.Printf("  sign_pub:      %s\n", ks->GetSigningPub(k65)
                ? crypto::ToHex(k65, 65).c_str() : "---");
      io.Printf("  api_key:       %s\n", ks->HasApiKey() && ks->GetApiKey(k32)
                ? crypto::ToHex(k32, 32).c_str() : "---");

      io.Println();
      RenderMenu(io);
      return ScreenAction::Stay();
    }
    case '2':
      waiting_for_card_ = true;
      dump_mode_ = false;
      io.Println("\nPresent a card or press 'b' to cancel.");
      return ScreenAction::Stay();
    case '3':
      waiting_for_card_ = true;
      dump_mode_ = true;
      io.Println("\nPresent a MIFARE Classic card or press 'b' to cancel.");
      return ScreenAction::Stay();
    case 'b': case 'B':
      return ScreenAction::Pop();
    default:
      io.Println("Unknown selection. Choose 1-3 or b.");
      io.Print("> ");
      return ScreenAction::Stay();
  }
}

ScreenAction DevMenuScreen::OnCard(ConsoleIO& io, ConsoleContext& ctx, const TagInfo& info) {
  if (!waiting_for_card_) return ScreenAction::Stay();

  io.Println();
  io.Printf("  UID:  %s\n", crypto::ToHex(info.uid, info.uid_len).c_str());
  io.Printf("  Type: %s\n", Pn532Wrapper::tagTypeToStr(info.type));

  if (dump_mode_) {
    if (!info.is_classic()) {
      io.Println("  [ERR] Not a MIFARE Classic card.");
      io.Println("\nPresent another card or press 'b' to cancel.");
      return ScreenAction::Stay();
    }
    if (!ctx.nfc) {
      io.Println("  [ERR] PN532 wrapper unavailable.");
      io.Println("\nPress 'b' to cancel.");
      return ScreenAction::Stay();
    }

    uint8_t div_key[16];
    const bool has_div = ctx.key_store && ctx.key_store->GetClassicDivKey(div_key);
    if (!has_div) {
      io.Println("  [WARN] cls_div_key not set — will only try factory keys.");
    }

    Classic& cls = ctx.nfc->classic();
    for (uint8_t s = 0; s < CLASSIC_SECTOR_COUNT; ++s) {
      const uint8_t first_block = static_cast<uint8_t>(s * 4);
      const char* key_label = TryAuthSector(cls, div_key, has_div,
                                            info.uid, info.uid_len,
                                            s, first_block);
      if (!key_label) {
        io.Printf("  S%2u  LOCKED\n", static_cast<unsigned>(s));
        continue;
      }
      io.Printf("  S%2u  [%s]\n", static_cast<unsigned>(s), key_label);

      // Trailer keys are never readable from the card (MIFARE protocol —
      // KeyA always reads as 00s, KeyB depends on access bits). We splice
      // whichever key the auth chain succeeded with into the trailer dump
      // at the correct byte positions so the output reflects the real card.
      uint8_t ka[6], kb[6];
      const bool from_factory = (key_label[0] == 'f');  // "factory A" / "factory B"
      if (from_factory) {
        memcpy(ka, kFactoryKey, 6);
        memcpy(kb, kFactoryKey, 6);
      } else {
        card_crypto::DiversifyClassic(div_key, info.uid, info.uid_len, s, 0, ka);
        card_crypto::DiversifyClassic(div_key, info.uid, info.uid_len, s, 1, kb);
      }

      for (uint8_t rel = 0; rel < 4; ++rel) {
        const uint8_t block = static_cast<uint8_t>(s * 4 + rel);
        uint8_t buf[16];
        if (!cls.ReadDataBlock(block, buf)) {
          io.Printf("    B%02u: <read failed>\n", static_cast<unsigned>(block));
          continue;
        }
        if (rel == 3) {
          // Trailer layout: [0..5]=KeyA, [6..9]=access bits, [10..15]=KeyB.
          memcpy(buf,      ka, 6);
          memcpy(buf + 10, kb, 6);
        }
        io.Printf("    B%02u: %s\n", static_cast<unsigned>(block),
                  crypto::ToHex(buf, 16).c_str());
      }
    }

    io.Println("\nDone.");
    io.Println("Present another card or press 'b' to cancel.");
    return ScreenAction::Stay();
  }

  if (!ctx.key_store) {
    io.Println("[ERR] KeyStore unavailable");
    io.Println("\nPresent another card or press 'b' to cancel.");
    return ScreenAction::Stay();
  }

  if (info.is_classic()) {
    uint8_t div_key[16];
    if (!ctx.key_store->GetClassicDivKey(div_key)) {
      io.Println("  cls_div_key not set ---");
    } else {
      for (uint8_t s = 0; s < CLASSIC_SECTOR_COUNT; ++s) {
        uint8_t ka[6], kb[6];
        const bool ok = card_crypto::DiversifyClassic(div_key, info.uid, info.uid_len, s, 0, ka) &&
                        card_crypto::DiversifyClassic(div_key, info.uid, info.uid_len, s, 1, kb);
        if (!ok) {
          io.Printf("  Sector %2u  FAIL\n", static_cast<unsigned>(s));
          continue;
        }
        io.Printf("  Sector %2u  A=%s  B=%s\n",
                  static_cast<unsigned>(s),
                  crypto::ToHex(ka, 6).c_str(),
                  crypto::ToHex(kb, 6).c_str());
      }
    }
  } else if (info.type == TagType::kMifareUltralight) {
    uint8_t ul_key[16];
    if (!ctx.key_store->GetUlDivKey(ul_key)) {
      io.Println("  ul_div_key not set ---");
    } else {
      uint8_t pwd[4], pack[2];
      if (card_crypto::DiversifyUltralight(ul_key, info.uid, info.uid_len, pwd, pack)) {
        io.Printf("  PWD:  %s\n", crypto::ToHex(pwd, 4).c_str());
        io.Printf("  PACK: %s\n", crypto::ToHex(pack, 2).c_str());
      } else {
        io.Println("  Diversification FAIL");
      }
    }
  } else if (info.is_desfire()) {
    uint8_t app_key[16];
    if (ctx.key_store->HasDfAppDivKey() && ctx.key_store->GetDfAppDivKey(app_key)) {
      io.Println("  -- App Keys --");
      for (uint8_t slot = 0; slot < 3; ++slot) {
        uint8_t derived[16];
        if (card_crypto::DiversifyDESFire(app_key, info.uid, info.uid_len, slot, derived)) {
          io.Printf("  Slot %u: %s\n", slot, crypto::ToHex(derived, 16).c_str());
        } else {
          io.Printf("  Slot %u: FAIL\n", slot);
        }
      }
    } else {
      io.Println("  df_app_div_key not set ---");
    }
    uint8_t picc_key[16];
    if (ctx.key_store->HasDfPiccDivKey() && ctx.key_store->GetDfPiccDivKey(picc_key)) {
      uint8_t derived[16];
      if (card_crypto::DiversifyDESFire(picc_key, info.uid, info.uid_len, 0x00, derived)) {
        io.Printf("  PICC:   %s\n", crypto::ToHex(derived, 16).c_str());
      }
    } else {
      io.Println("  df_picc_div_key not set ---");
    }
    uint8_t app_key_prev[16];
    if (ctx.key_store->HasDfAppDivKeyPrev() && ctx.key_store->GetDfAppDivKeyPrev(app_key_prev)) {
      io.Println("  -- App Keys (prev) --");
      for (uint8_t slot = 0; slot < 3; ++slot) {
        uint8_t derived[16];
        if (card_crypto::DiversifyDESFire(app_key_prev, info.uid, info.uid_len, slot, derived)) {
          io.Printf("  Slot %u: %s\n", slot, crypto::ToHex(derived, 16).c_str());
        } else {
          io.Printf("  Slot %u: FAIL\n", slot);
        }
      }
    }
    uint8_t picc_key_prev[16];
    if (ctx.key_store->HasDfPiccDivKeyPrev() && ctx.key_store->GetDfPiccDivKeyPrev(picc_key_prev)) {
      uint8_t derived[16];
      if (card_crypto::DiversifyDESFire(picc_key_prev, info.uid, info.uid_len, 0x00, derived)) {
        io.Printf("  PICC (prev): %s\n", crypto::ToHex(derived, 16).c_str());
      }
    }
  } else {
    io.Println("  [INFO] Diversification not supported for this card type");
  }

  io.Println("\nPresent another card or press 'b' to cancel.");
  return ScreenAction::Stay();
}

}  // namespace asys::console

#endif
