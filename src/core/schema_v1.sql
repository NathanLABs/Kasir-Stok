-- Skema versi 1. Uang dalam Rupiah, banyaknya dalam seperseribu satuan dasar, waktu dalam milidetik UTC,
-- dan day sebagai tanggal menurut waktu komputer. Satu baris paling banyak memuat satu akhir pernyataan.
PRAGMA application_id = 0x4B535431;
CREATE TABLE settings (key TEXT PRIMARY KEY, value TEXT NOT NULL) WITHOUT ROWID;
CREATE TABLE assets (key TEXT PRIMARY KEY, data BLOB NOT NULL);
CREATE TABLE users (
  id INTEGER PRIMARY KEY, name TEXT NOT NULL COLLATE NOCASE UNIQUE,
  role INTEGER NOT NULL CHECK (role IN (0, 1)),            -- 0 Kasir, 1 Pemilik
  pin_hash BLOB NOT NULL, pin_salt BLOB NOT NULL, pin_rounds INTEGER NOT NULL,
  failed_count INTEGER NOT NULL DEFAULT 0, locked_until INTEGER NOT NULL DEFAULT 0,
  active INTEGER NOT NULL DEFAULT 1);
CREATE UNIQUE INDEX one_owner ON users(role) WHERE role = 1;
CREATE TABLE categories (
  id INTEGER PRIMARY KEY, name TEXT NOT NULL COLLATE NOCASE UNIQUE,
  color INTEGER NOT NULL CHECK (color BETWEEN 0 AND 7), sort INTEGER NOT NULL);
CREATE TABLE items (
  id INTEGER PRIMARY KEY, name TEXT NOT NULL, name_key TEXT NOT NULL,
  category_id INTEGER NOT NULL REFERENCES categories(id),
  kind INTEGER NOT NULL CHECK (kind IN (0, 1, 2)),         -- 0 Hitungan, 1 Timbangan, 2 Takaran
  stock_qty INTEGER NOT NULL DEFAULT 0 CHECK (stock_qty >= 0),
  stock_value INTEGER NOT NULL DEFAULT 0 CHECK (stock_value >= 0),
  last_unit_cost INTEGER NOT NULL DEFAULT 0, has_cost INTEGER NOT NULL DEFAULT 0,
  low_qty INTEGER NOT NULL DEFAULT 0, archived INTEGER NOT NULL DEFAULT 0,
  created_at INTEGER NOT NULL);
CREATE INDEX items_name ON items(archived, name_key);
CREATE TABLE item_units (
  id INTEGER PRIMARY KEY, item_id INTEGER NOT NULL REFERENCES items(id),
  name TEXT NOT NULL, factor INTEGER NOT NULL CHECK (factor > 0),  -- seperseribu satuan dasar; satuan dasar 1000
  is_base INTEGER NOT NULL, price INTEGER NOT NULL CHECK (price > 0),
  barcode TEXT, active INTEGER NOT NULL DEFAULT 1);
CREATE UNIQUE INDEX one_base_unit ON item_units(item_id) WHERE is_base = 1;
CREATE INDEX unit_item ON item_units(item_id);
CREATE INDEX unit_barcode ON item_units(barcode) WHERE barcode IS NOT NULL;
CREATE TABLE sales (
  id INTEGER PRIMARY KEY, token TEXT NOT NULL UNIQUE,
  day TEXT NOT NULL, number INTEGER NOT NULL, created_at INTEGER NOT NULL,
  user_id INTEGER NOT NULL REFERENCES users(id), approved_by INTEGER REFERENCES users(id),
  subtotal INTEGER NOT NULL, discount INTEGER NOT NULL CHECK (discount >= 0),
  total INTEGER NOT NULL CHECK (total = subtotal - discount AND total >= 0),
  UNIQUE (day, number));
CREATE TABLE sale_lines (
  id INTEGER PRIMARY KEY, sale_id INTEGER NOT NULL REFERENCES sales(id), position INTEGER NOT NULL,
  item_id INTEGER NOT NULL REFERENCES items(id), item_name TEXT NOT NULL, kind INTEGER NOT NULL,
  unit_name TEXT NOT NULL, unit_factor INTEGER NOT NULL,
  qty INTEGER NOT NULL CHECK (qty > 0), base_qty INTEGER NOT NULL CHECK (base_qty > 0),
  unit_price INTEGER NOT NULL, amount INTEGER NOT NULL, discount_share INTEGER NOT NULL, cost INTEGER NOT NULL);
CREATE INDEX lines_sale ON sale_lines(sale_id);
CREATE INDEX lines_item ON sale_lines(item_id, sale_id);
CREATE TABLE payments (
  id INTEGER PRIMARY KEY, sale_id INTEGER NOT NULL REFERENCES sales(id),
  method INTEGER NOT NULL CHECK (method IN (0, 1, 2, 3)),  -- 0 Tunai, 1 QRIS, 2 Transfer, 3 Kasbon
  amount INTEGER NOT NULL CHECK (amount >= 0), tendered INTEGER NOT NULL, change INTEGER NOT NULL CHECK (change >= 0));
CREATE INDEX payments_sale ON payments(sale_id);
CREATE TABLE voids (
  sale_id INTEGER PRIMARY KEY REFERENCES sales(id), at INTEGER NOT NULL, day TEXT NOT NULL,
  user_id INTEGER NOT NULL REFERENCES users(id), approved_by INTEGER NOT NULL REFERENCES users(id),
  reason INTEGER NOT NULL, note TEXT NOT NULL, refund_method INTEGER NOT NULL);
CREATE TABLE stock_moves (
  id INTEGER PRIMARY KEY, item_id INTEGER NOT NULL REFERENCES items(id), at INTEGER NOT NULL, day TEXT NOT NULL,
  kind INTEGER NOT NULL CHECK (kind IN (0, 1, 2, 3, 4)),   -- 0 Masuk, 1 Jual, 2 Batal, 3 Retur, 4 Koreksi
  qty INTEGER NOT NULL, value INTEGER NOT NULL, balance_qty INTEGER NOT NULL, balance_value INTEGER NOT NULL,
  sale_id INTEGER REFERENCES sales(id), reason INTEGER, note TEXT NOT NULL DEFAULT '',
  user_id INTEGER NOT NULL REFERENCES users(id), approved_by INTEGER REFERENCES users(id));
CREATE INDEX moves_item ON stock_moves(item_id, id);
CREATE INDEX moves_day ON stock_moves(day, id);
CREATE TABLE drafts (
  id INTEGER PRIMARY KEY, token TEXT NOT NULL UNIQUE, held INTEGER NOT NULL, label TEXT NOT NULL DEFAULT '',
  payload TEXT NOT NULL, updated_at INTEGER NOT NULL);
CREATE UNIQUE INDEX one_active_draft ON drafts(held) WHERE held = 0;
CREATE TABLE audit_log (
  id INTEGER PRIMARY KEY, at INTEGER NOT NULL, user_id INTEGER, approved_by INTEGER,
  action TEXT NOT NULL, detail TEXT NOT NULL);

-- Transaksi, pembayaran, dan riwayat stok hanya bisa ditambah.
CREATE TRIGGER sales_no_update BEFORE UPDATE ON sales BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER sales_no_delete BEFORE DELETE ON sales BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER sale_lines_no_update BEFORE UPDATE ON sale_lines BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER sale_lines_no_delete BEFORE DELETE ON sale_lines BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER payments_no_update BEFORE UPDATE ON payments BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER payments_no_delete BEFORE DELETE ON payments BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER voids_no_update BEFORE UPDATE ON voids BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER voids_no_delete BEFORE DELETE ON voids BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER stock_moves_no_update BEFORE UPDATE ON stock_moves BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER stock_moves_no_delete BEFORE DELETE ON stock_moves BEGIN SELECT RAISE(ABORT, 'immutable'); END;
