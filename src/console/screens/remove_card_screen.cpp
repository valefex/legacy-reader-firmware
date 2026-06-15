#include "console/screens/remove_card_screen.h"

#include <Arduino.h>

#include "hal/pn532_wrapper.h"
#include "repo/card_repo.h"
#include "services/classic_enroll.h"
#include "services/desfire_enroll.h"
#include "util/utils.h"

namespace asys::console {

void RemoveCardScreen::OnEnter(ConsoleIO& io, ConsoleContext&) {
  io.Println("\n== Remove Card ==");
  io.Println("Resets the card to factory keys AND deletes its DB entry.");
  io.Println("Present the card to remove...");
  io.Println("(Press 'b' to cancel)");
  start_time_ = millis();
}

ScreenAction RemoveCardScreen::OnLine(ConsoleIO& io, ConsoleContext&, const std::string& line) {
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

ScreenAction RemoveCardScreen::OnCard(ConsoleIO& io, ConsoleContext& ctx, const TagInfo& info) {
  io.Println();
  io.Printf("Card: %s (%s)\n",
            UidToHexString(info.uid, info.uid_len).c_str(),
            Pn532Wrapper::tagTypeToStr(info.type));

  // Card-side factory reset.
  if (info.is_classic()) {
    if (!ctx.enroller) {
      io.Println("[WARN] Enroller unavailable — skipping card-side reset.");
    } else {
      using RR = asys::ClassicEnroller::ResetResult;
      const RR result = ctx.enroller->FactoryReset(info.uid, info.uid_len);
      switch (result) {
        case RR::kOk:          io.Println("[OK] Card reset to factory keys"); break;
        case RR::kCardRemoved: io.Println("[WARN] Card removed during reset - try again"); break;
        case RR::kPartial:     io.Println("[WARN] Card factory reset incomplete (see logs)"); break;
      }
    }
  } else if (info.is_desfire()) {
    if (!ctx.df_enroller) {
      io.Println("[WARN] DESFire enroller unavailable — skipping card-side reset.");
    } else {
      using DR = asys::DesfireEnroller::ResetResult;
      const DR result = ctx.df_enroller->FactoryReset(info.uid, info.uid_len);
      switch (result) {
        case DR::kOk:                 io.Println("[OK] DESFire reset (App deleted, PICC MK back to 2TDEA)"); break;
        case DR::kAuthFailed:         io.Println("[ERR] PICC MK didn't match — foreign card."); break;
        case DR::kPN532Error:         io.Println("[ERR] Hardware error during reset (see logs)"); break;
        case DR::kKeyStoreUnavailable: io.Println("[ERR] KeyStore missing df_picc_div_key"); break;
      }
    }
  } else {
    io.Println("[WARN] Card-side factory reset only for Classic / DESFire.");
  }

  // DB cleanup — works whether the card was in the DB or not.
  if (ctx.card_repo) {
    const bool was_in_db = ctx.card_repo->Exists(info.uid, info.uid_len);
    if (was_in_db) {
      if (ctx.card_repo->Remove(info.uid, info.uid_len)) {
        io.Println("[OK] Removed from database (permissions deleted via CASCADE)");
      } else {
        io.Println("[ERR] Database error removing card");
      }
    } else {
      io.Println("[INFO] Card was not in database (lost+found recovery OK)");
    }
  }

  io.Println("\nPresent another card or press 'b' to cancel.");
  start_time_ = millis();
  return ScreenAction::Stay();
}

}  // namespace asys::console
