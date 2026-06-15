#include "console/screens/enroll_card_screen.h"

#include <Arduino.h>

#include "hal/pn532_wrapper.h"
#include "repo/card_repo.h"
#include "repo/permission_repo.h"
#include "services/classic_enroll.h"
#include "services/desfire_enroll.h"
#include "storage/db.h"
#include "util/utils.h"

namespace asys::console {

namespace {

bool EnsureDbEntry(ConsoleContext& ctx, const TagInfo& info, ConsoleIO& io) {
  if (!ctx.db || !ctx.card_repo || !ctx.perm_repo) {
    io.Println("[ERR] Repositories not available");
    return false;
  }
  const bool existed = ctx.card_repo->Exists(info.uid, info.uid_len);

  CardRow row;
  row.uid.assign(info.uid, info.uid + info.uid_len);
  row.type = TagTypeToCardType(info.type);
  row.format_ver = 1;
  row.card_hash.clear();

  ctx.db->BeginTransaction();
  if (!ctx.card_repo->Upsert(row)) {
    ctx.db->Rollback();
    io.Println("[ERR] Database error (card upsert failed)");
    return false;
  }
  if (!existed && !ctx.perm_repo->CreateDefaultPermission(info.uid, info.uid_len)) {
    ctx.db->Rollback();
    io.Println("[ERR] Database error (permission insert failed)");
    return false;
  }
  ctx.db->Commit();
  return true;
}

}  // namespace

void EnrollCardScreen::OnEnter(ConsoleIO& io, ConsoleContext&) {
  io.Println("\n== Enroll Card ==");
  io.Println("Please present a card...");
  io.Println("(Press 'b' to cancel)");
  start_time_ = millis();
}

ScreenAction EnrollCardScreen::OnLine(ConsoleIO& io, ConsoleContext&, const std::string& line) {
  if (line == "b" || line == "B") {
    io.Println("Cancelled.");
    return ScreenAction::Pop();
  }
  if (millis() - start_time_ > kCardWaitTimeoutMs) {
    io.Println("[ERR] Timeout - no card detected");
    return ScreenAction::Pop();
  }
  return ScreenAction::Stay();
}

ScreenAction EnrollCardScreen::OnCard(ConsoleIO& io, ConsoleContext& ctx, const TagInfo& info) {
  io.Println();

  if (!IsSupportedCardType(info.type)) {
    io.Println("[ERR] Card type not supported");
    io.Printf("  Detected: %s\n", Pn532Wrapper::tagTypeToStr(info.type));
    io.Println("\nPress Enter to return...");
    return ScreenAction::Stay();
  }

  io.Println("[OK] Card detected");
  io.Printf("  UID:  %s\n", UidToHexString(info.uid, info.uid_len).c_str());
  io.Printf("  Type: %s\n", Pn532Wrapper::tagTypeToStr(info.type));

  if (info.is_desfire()) {
    if (!ctx.df_enroller) {
      io.Println("\n[ERR] DESFire enroller not initialized.");
      io.Println("\nPress Enter to return...");
      return ScreenAction::Stay();
    }
    const DesfireEnrollState dr = ctx.df_enroller->Enroll(info.uid, info.uid_len);
    switch (dr) {
      case DesfireEnrollState::kFreshEnrolled:
        io.Println("\n[OK] DESFire freshly enrolled (PICC MK + App + signature)");
        if (EnsureDbEntry(ctx, info, io)) {
          io.Printf("[OK] Type: %s\n", CardTypeToString(TagTypeToCardType(info.type)));
          io.Println("[OK] Full access (24/7) granted");
          if (ctx.card_repo) io.Printf("[OK] Total cards: %d\n", ctx.card_repo->Count());
        }
        break;
      case DesfireEnrollState::kAlreadyEnrolled:
        io.Println("\n[OK] DESFire was already enrolled (signature verified)");
        if (EnsureDbEntry(ctx, info, io)) {
          io.Println("[OK] Permission ensured in database");
        }
        break;
      case DesfireEnrollState::kMigratedFromPrev:
        io.Println("\n[OK] DESFire migrated from previous key generation to current");
        if (EnsureDbEntry(ctx, info, io)) {
          io.Println("[OK] Permission ensured in database");
        }
        break;
      case DesfireEnrollState::kAlreadyEnrolledBadSig:
        io.Println("\n[WARN] DESFire enrolled but signature does NOT verify.");
        io.Println("  Use 'Remove Card' to reset, then enroll again.");
        break;
      case DesfireEnrollState::kAuthFailed:
        io.Println("\n[ERR] PICC MK didn't match current/prev/default — foreign card.");
        break;
      case DesfireEnrollState::kPN532Error:
        io.Println("\n[ERR] Hardware error during DESFire enrollment.");
        io.Println("  Re-present the card and try again.");
        break;
      case DesfireEnrollState::kKeyStoreUnavailable:
        io.Println("\n[ERR] KeyStore missing required keys (df_app, df_picc, sign).");
        io.Println("  Set DESFire keys in Other → Keys first.");
        break;
    }
    io.Println("\nPress Enter to return...");
    return ScreenAction::Stay();
  }

  if (!ctx.enroller) {
    io.Println("\n[ERR] Enroller not initialized.");
    io.Println("\nPress Enter to return...");
    return ScreenAction::Stay();
  }

  const EnrollState result = ctx.enroller->Enroll(info.uid, info.uid_len);

  switch (result) {
    case EnrollState::kFreshEnrolled:
      io.Println("\n[OK] Card freshly enrolled (16 sectors + signature)");
      if (EnsureDbEntry(ctx, info, io)) {
        io.Printf("[OK] Type: %s\n", CardTypeToString(TagTypeToCardType(info.type)));
        io.Println("[OK] Full access (24/7) granted");
        if (ctx.card_repo) io.Printf("[OK] Total cards: %d\n", ctx.card_repo->Count());
      }
      break;

    case EnrollState::kAlreadyEnrolled:
      io.Println("\n[OK] Card was already enrolled (signature verified)");
      if (EnsureDbEntry(ctx, info, io)) {
        io.Println("[OK] Permission ensured in database");
      }
      break;

    case EnrollState::kRecoveredPartial:
      io.Println("\n[OK] Card was half-enrolled — completed now (no FactoryReset needed)");
      if (EnsureDbEntry(ctx, info, io)) {
        io.Printf("[OK] Type: %s\n", CardTypeToString(TagTypeToCardType(info.type)));
        if (ctx.card_repo) io.Printf("[OK] Total cards: %d\n", ctx.card_repo->Count());
      }
      break;

    case EnrollState::kAlreadyEnrolledBadSig:
      io.Println("\n[WARN] Card is enrolled but its signature does NOT verify.");
      io.Println("  Use 'Remove Card' to reset, then enroll again.");
      io.Println("  No database changes made.");
      break;

    case EnrollState::kAuthFailed:
      io.Println("\n[ERR] Card has unknown keys — neither factory nor diversified Key A worked.");
      io.Println("  No database changes made.");
      break;

    case EnrollState::kPN532Error:
      io.Println("\n[ERR] Hardware error during enrollment.");
      io.Println("  Re-present the card and try again.");
      break;

    case EnrollState::kKeyStoreUnavailable:
      io.Println("\n[ERR] KeyStore missing required keys (DivKey or signing keypair).");
      io.Println("  Set Classic Div Key in Other → Keys first.");
      break;
  }

  io.Println("\nPress Enter to return...");
  return ScreenAction::Stay();
}

}  // namespace asys::console
