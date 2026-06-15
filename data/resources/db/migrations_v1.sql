PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS device_cards (
  card_uid    BLOB PRIMARY KEY,
  card_type   INTEGER NOT NULL,            -- 0=CLASSIC, 1=DF_EV1, 2=DF_EV1_RandUID
  format_ver  INTEGER NOT NULL DEFAULT 1,
  key_a_enc   BLOB,
  key_b_enc   BLOB,
  card_hash   BLOB
);

CREATE INDEX IF NOT EXISTS idx_device_cards_type ON device_cards(card_type);

CREATE TABLE IF NOT EXISTS device_permissions (
  perm_id           INTEGER PRIMARY KEY AUTOINCREMENT,
  card_uid          BLOB NOT NULL,
  weekday_start     INTEGER,        -- NULL = all days (0-6 = Sun-Sat)
  weekday_end       INTEGER,        -- NULL = all days
  daily_start_min   INTEGER,        -- NULL = whole day (0 = 00:00)
  daily_end_min     INTEGER,        -- NULL = whole day (1439 = 23:59)
  apply_in_holiday  INTEGER,        -- NULL = don't care, 0 = no, 1 = yes
  expires_ts        INTEGER,        -- NULL = never expires
  updated_at_ts     INTEGER NOT NULL,
  FOREIGN KEY(card_uid) REFERENCES device_cards(card_uid) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_perm_uid ON device_permissions(card_uid);

CREATE TABLE IF NOT EXISTS device_holidays (
  holiday_id    INTEGER PRIMARY KEY AUTOINCREMENT,
  date_from_ts  INTEGER NOT NULL,
  date_until_ts INTEGER NOT NULL,
  description   TEXT
);

CREATE TABLE IF NOT EXISTS device_log (
  log_id     INTEGER PRIMARY KEY AUTOINCREMENT,
  card_uid   BLOB NOT NULL,
  card_type  INTEGER NOT NULL,
  result     INTEGER NOT NULL,
  event_time INTEGER NOT NULL,
  synced     INTEGER NOT NULL DEFAULT 0
);

CREATE INDEX IF NOT EXISTS idx_log_time ON device_log(event_time);
CREATE INDEX IF NOT EXISTS idx_log_synced ON device_log(synced);
