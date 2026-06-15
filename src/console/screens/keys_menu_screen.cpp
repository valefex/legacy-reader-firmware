#define LOG_TAG "KEYSMENU"

#include "console/screens/keys_menu_screen.h"

#include <vector>

#include "util/crypto.h"
#include "util/key_store.h"
#include "util/log.h"

namespace asys::console {

namespace {

void RenderMenu(ConsoleIO& io) {
  io.Print(
      "\n== Keys ==\n"
      "1) Classic Div Key\n"
      "2) Ultralight Div Key\n"
      "3) DESFire App Key (rotate)\n"
      "4) DESFire PICC Key (rotate)\n"
      "5) API Key\n"
      "6) Classic Signing (secp128r1)\n"
      "7) DESFire Signing (P-256)\n"
      "b) Back\n"
      "> ");
}

uint8_t ExpectedBytes(uint8_t key_id) {
  switch (key_id) {
    case 5: return 32;  // API key
    default: return 16; // all others are AES-128
  }
}

}  // namespace

void KeysMenuScreen::OnEnter(ConsoleIO& io, ConsoleContext&) {
  RenderMenu(io);
}

ScreenAction KeysMenuScreen::OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) {
  if (!ctx.key_store) {
    io.Println("[ERR] KeyStore unavailable");
    return ScreenAction::Pop();
  }

  // --- Signing keypair confirmation (pending_key_: 6=Classic, 7=DESFire) ---
  if (phase_ == Phase::kWaitConfirm) {
    if (line == "g" || line == "G") {
      phase_ = Phase::kMenu;
      if (pending_key_ == 6) {
        uint8_t priv[16], pub[32];
        if (!crypto::Secp128r1GenerateKeypair(priv, pub)) {
          io.Println("[ERR] Keypair generation failed");
        } else if (!ctx.key_store->PutClassicSignPriv(priv) || !ctx.key_store->PutClassicSignPub(pub)) {
          io.Println("[ERR] Failed to write keypair to NVS");
        } else {
          io.Printf("[OK] Classic signing keypair\n  priv: %s\n  pub:  %s\n",
                    crypto::ToHex(priv, 16).c_str(), crypto::ToHex(pub, 32).c_str());
          LOGI("Classic signing keypair generated");
        }
      } else {
        uint8_t priv[32], pub[65];
        if (!crypto::EcdsaGenerateKeypair(priv, pub)) {
          io.Println("[ERR] Keypair generation failed");
        } else if (!ctx.key_store->PutSigningPriv(priv) || !ctx.key_store->PutSigningPub(pub)) {
          io.Println("[ERR] Failed to write keypair to NVS");
        } else {
          io.Printf("[OK] DESFire signing keypair\n  priv: %s\n  pub:  %s\n",
                    crypto::ToHex(priv, 32).c_str(), crypto::ToHex(pub, 65).c_str());
          LOGI("DESFire signing keypair generated");
        }
      }
      RenderMenu(io);
      return ScreenAction::Stay();
    }
    if (line == "p" || line == "P") {
      phase_ = Phase::kWaitSignHex;
      // pending_key_ 60/70 = priv input for Classic/DESFire
      pending_key_ = (pending_key_ == 6) ? 60 : 70;
      io.Printf("Priv (%u hex): ", (pending_key_ == 60) ? 32u : 64u);
      return ScreenAction::Stay();
    }
    if (line == "u" || line == "U") {
      phase_ = Phase::kWaitSignHex;
      // pending_key_ 61/71 = pub input for Classic/DESFire
      pending_key_ = (pending_key_ == 6) ? 61 : 71;
      io.Printf("Pub (%u hex): ", (pending_key_ == 61) ? 64u : 130u);
      return ScreenAction::Stay();
    }
    phase_ = Phase::kMenu;
    io.Println("Cancelled.");
    RenderMenu(io);
    return ScreenAction::Stay();
  }

  // --- Signing hex input phase ---
  if (phase_ == Phase::kWaitSignHex) {
    phase_ = Phase::kMenu;

    if (line == "b" || line == "B") {
      io.Println("Cancelled.");
      RenderMenu(io);
      return ScreenAction::Stay();
    }

    auto* ks = ctx.key_store;
    std::vector<uint8_t> bytes;

    if (pending_key_ == 60) {
      // Classic priv (16B = 32 hex)
      if (line.size() != 32) {
        io.Printf("[ERR] Expected 32 hex chars, got %u\n", static_cast<unsigned>(line.size()));
        RenderMenu(io);
        return ScreenAction::Stay();
      }
      if (!crypto::FromHex(line, bytes) || bytes.size() != 16) {
        io.Println("[ERR] Invalid hex string");
        RenderMenu(io);
        return ScreenAction::Stay();
      }
      uint8_t pub[32];
      if (!crypto::Secp128r1PubFromPriv(bytes.data(), pub)) {
        io.Println("[ERR] Failed to derive public key");
        RenderMenu(io);
        return ScreenAction::Stay();
      }
      if (!ks->PutClassicSignPriv(bytes.data()) || !ks->PutClassicSignPub(pub)) {
        io.Println("[ERR] Failed to write keypair to NVS");
      } else {
        io.Printf("[OK] Classic signing keypair\n  priv: %s\n  pub:  %s\n",
                  crypto::ToHex(bytes.data(), 16).c_str(), crypto::ToHex(pub, 32).c_str());
        LOGI("Classic signing priv set (pub derived)");
      }
    } else if (pending_key_ == 61) {
      // Classic pub only (32B = 64 hex)
      if (line.size() != 64) {
        io.Printf("[ERR] Expected 64 hex chars, got %u\n", static_cast<unsigned>(line.size()));
        RenderMenu(io);
        return ScreenAction::Stay();
      }
      if (!crypto::FromHex(line, bytes) || bytes.size() != 32) {
        io.Println("[ERR] Invalid hex string");
        RenderMenu(io);
        return ScreenAction::Stay();
      }
      if (!ks->PutClassicSignPub(bytes.data())) {
        io.Println("[ERR] Failed to write pub key to NVS");
      } else {
        ks->DelClassicSignPriv();
        io.Printf("[OK] Stored Classic signing pub: %s\n", crypto::ToHex(bytes.data(), 32).c_str());
        LOGI("Classic signing pub set (reader-only, priv removed)");
      }
    } else if (pending_key_ == 70) {
      // DESFire priv (32B = 64 hex)
      if (line.size() != 64) {
        io.Printf("[ERR] Expected 64 hex chars, got %u\n", static_cast<unsigned>(line.size()));
        RenderMenu(io);
        return ScreenAction::Stay();
      }
      if (!crypto::FromHex(line, bytes) || bytes.size() != 32) {
        io.Println("[ERR] Invalid hex string");
        RenderMenu(io);
        return ScreenAction::Stay();
      }
      uint8_t pub[65];
      if (!crypto::EcdsaPubFromPriv(bytes.data(), pub)) {
        io.Println("[ERR] Failed to derive public key");
        RenderMenu(io);
        return ScreenAction::Stay();
      }
      if (!ks->PutSigningPriv(bytes.data()) || !ks->PutSigningPub(pub)) {
        io.Println("[ERR] Failed to write keypair to NVS");
      } else {
        io.Printf("[OK] DESFire signing keypair\n  priv: %s\n  pub:  %s\n",
                  crypto::ToHex(bytes.data(), 32).c_str(), crypto::ToHex(pub, 65).c_str());
        LOGI("DESFire signing priv set (pub derived)");
      }
    } else {
      // DESFire pub only (65B = 130 hex)
      if (line.size() != 130) {
        io.Printf("[ERR] Expected 130 hex chars, got %u\n", static_cast<unsigned>(line.size()));
        RenderMenu(io);
        return ScreenAction::Stay();
      }
      if (!crypto::FromHex(line, bytes) || bytes.size() != 65) {
        io.Println("[ERR] Invalid hex string");
        RenderMenu(io);
        return ScreenAction::Stay();
      }
      if (!ks->PutSigningPub(bytes.data())) {
        io.Println("[ERR] Failed to write pub key to NVS");
      } else {
        ks->DelSigningPriv();
        io.Printf("[OK] Stored DESFire signing pub: %s\n", crypto::ToHex(bytes.data(), 65).c_str());
        LOGI("DESFire signing pub set (reader-only, priv removed)");
      }
    }

    RenderMenu(io);
    return ScreenAction::Stay();
  }

  // --- Hex input phase ---
  if (phase_ == Phase::kWaitHex) {
    phase_ = Phase::kMenu;

    if (line == "b" || line == "B") {
      io.Println("Cancelled.");
      RenderMenu(io);
      return ScreenAction::Stay();
    }

    const uint8_t expected = ExpectedBytes(pending_key_);
    const size_t expected_hex = expected * 2;
    std::vector<uint8_t> bytes;

    if (line == "r" || line == "R") {
      if (pending_key_ == 5) {
        io.Println("[ERR] API key must be set from backend");
        RenderMenu(io);
        return ScreenAction::Stay();
      }
      bytes.resize(expected);
      crypto::RandomBytes(bytes.data(), expected);
    } else {
      if (line.size() != expected_hex) {
        io.Printf("[ERR] Expected %u hex chars, got %u\n",
                  static_cast<unsigned>(expected_hex), static_cast<unsigned>(line.size()));
        RenderMenu(io);
        return ScreenAction::Stay();
      }
      if (!crypto::FromHex(line, bytes) || bytes.size() != expected) {
        io.Println("[ERR] Invalid hex string");
        RenderMenu(io);
        return ScreenAction::Stay();
      }
    }

    auto* ks = ctx.key_store;
    bool ok = false;

    switch (pending_key_) {
      case 1:  // Classic
        ok = ks->PutClassicDivKey(bytes.data());
        if (ok) LOGI("Classic div key set");
        break;
      case 2:  // Ultralight
        ok = ks->PutUlDivKey(bytes.data());
        if (ok) LOGI("UL div key set");
        break;
      case 3: {  // DESFire App (rotate)
        uint8_t current[16];
        if (ks->HasDfAppDivKey() && ks->GetDfAppDivKey(current)) {
          ks->PutDfAppDivKeyPrev(current);
        }
        ok = ks->PutDfAppDivKey(bytes.data());
        if (ok) {
          uint8_t ver = 0;
          ks->GetDfAppKeyVersion(&ver);
          ver++;
          ks->PutDfAppKeyVersion(ver);
          io.Printf("[OK] Rotated. Version: %u\n", ver);
          LOGI("DESFire app key rotated to v%u", ver);
        }
        break;
      }
      case 4: {  // DESFire PICC (rotate)
        uint8_t current[16];
        if (ks->HasDfPiccDivKey() && ks->GetDfPiccDivKey(current)) {
          ks->PutDfPiccDivKeyPrev(current);
        }
        ok = ks->PutDfPiccDivKey(bytes.data());
        if (ok) {
          uint8_t ver = 0;
          ks->GetDfPiccKeyVersion(&ver);
          ver++;
          ks->PutDfPiccKeyVersion(ver);
          io.Printf("[OK] Rotated. Version: %u\n", ver);
          LOGI("DESFire PICC key rotated to v%u", ver);
        }
        break;
      }
      case 5:  // API Key
        ok = ks->PutApiKey(bytes.data());
        if (ok) LOGI("API key set");
        break;
    }

    if (ok) {
      io.Printf("[OK] Stored: %s\n", crypto::ToHex(bytes.data(), expected).c_str());
    } else if (pending_key_ != 3 && pending_key_ != 4) {
      io.Println("[ERR] Failed to write key to NVS");
    }

    RenderMenu(io);
    return ScreenAction::Stay();
  }

  // --- Menu phase ---
  if (line.empty()) { io.Print("> "); return ScreenAction::Stay(); }

  switch (line[0]) {
    case '1': case '2': case '3': case '4': case '5':
      pending_key_ = line[0] - '0';
      phase_ = Phase::kWaitHex;
      if (pending_key_ == 5) {
        io.Print("Enter 64 hex chars (b=cancel): ");
      } else {
        io.Printf("Enter %u hex chars (r=random, b=cancel): ",
                  static_cast<unsigned>(ExpectedBytes(pending_key_) * 2));
      }
      return ScreenAction::Stay();
    case '6':
      pending_key_ = 6;
      phase_ = Phase::kWaitConfirm;
      io.Print("g=generate, p=set priv (32 hex), u=set pub (64 hex), b=cancel: ");
      return ScreenAction::Stay();
    case '7':
      pending_key_ = 7;
      phase_ = Phase::kWaitConfirm;
      io.Print("g=generate, p=set priv (64 hex), u=set pub (130 hex), b=cancel: ");
      return ScreenAction::Stay();
    case 'b': case 'B':
      return ScreenAction::Pop();
    default:
      io.Println("Unknown selection. Choose 1-7 or b.");
      io.Print("> ");
      return ScreenAction::Stay();
  }
}

}  // namespace asys::console
