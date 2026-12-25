-- Skema versi 2: kasbon, retur, dan laci uang. Tabel dan baris versi 1 tidak diubah sama sekali.
CREATE TABLE customers (
  id INTEGER PRIMARY KEY, name TEXT NOT NULL, name_key TEXT NOT NULL UNIQUE,
  phone TEXT NOT NULL DEFAULT '', created_at INTEGER NOT NULL);
CREATE TABLE returns (
  id INTEGER PRIMARY KEY, sale_id INTEGER NOT NULL REFERENCES sales(id), at INTEGER NOT NULL, day TEXT NOT NULL,
  user_id INTEGER NOT NULL REFERENCES users(id), approved_by INTEGER NOT NULL REFERENCES users(id),
  reason INTEGER NOT NULL, note TEXT NOT NULL,
  total INTEGER NOT NULL CHECK (total = to_debt + to_cash + to_transfer),
  to_debt INTEGER NOT NULL CHECK (to_debt >= 0), to_cash INTEGER NOT NULL CHECK (to_cash >= 0),
  to_transfer INTEGER NOT NULL CHECK (to_transfer >= 0));
CREATE INDEX returns_sale ON returns(sale_id);
CREATE INDEX returns_day ON returns(day);
CREATE TABLE return_lines (
  id INTEGER PRIMARY KEY, return_id INTEGER NOT NULL REFERENCES returns(id),
  sale_line_id INTEGER NOT NULL REFERENCES sale_lines(id), base_qty INTEGER NOT NULL CHECK (base_qty > 0),
  amount INTEGER NOT NULL CHECK (amount >= 0), cost INTEGER NOT NULL CHECK (cost >= 0),
  UNIQUE (return_id, sale_line_id));
CREATE INDEX return_lines_sale ON return_lines(sale_line_id);
CREATE TABLE debt_entries (
  id INTEGER PRIMARY KEY, customer_id INTEGER NOT NULL REFERENCES customers(id), at INTEGER NOT NULL, day TEXT NOT NULL,
  kind INTEGER NOT NULL CHECK (kind IN (0, 1, 2, 3, 4, 5)),  -- 0 Belanja, 1 Cicilan, 2 Batal, 3 Retur, 4 Dikembalikan, 5 Koreksi
  amount INTEGER NOT NULL CHECK (amount <> 0),               -- negatif: kasbonnya berkurang
  sale_id INTEGER REFERENCES sales(id), return_id INTEGER REFERENCES returns(id),
  method INTEGER CHECK (method IN (0, 1, 2)),                -- cara bayar cicilan
  note TEXT NOT NULL DEFAULT '', user_id INTEGER NOT NULL REFERENCES users(id), approved_by INTEGER REFERENCES users(id));
CREATE INDEX debt_customer ON debt_entries(customer_id, id);
CREATE INDEX debt_sale ON debt_entries(sale_id) WHERE sale_id IS NOT NULL;
CREATE UNIQUE INDEX one_debt_per_sale ON debt_entries(sale_id) WHERE kind = 0;
CREATE TABLE shifts (
  id INTEGER PRIMARY KEY, is_open INTEGER UNIQUE CHECK (is_open = 1),  -- NULL: sudah ditutup; hanya satu yang bisa buka
  opened_at INTEGER NOT NULL, opened_day TEXT NOT NULL, opened_by INTEGER NOT NULL REFERENCES users(id),
  opening INTEGER NOT NULL CHECK (opening >= 0),
  closed_at INTEGER, closed_by INTEGER REFERENCES users(id), expected INTEGER, counted INTEGER CHECK (counted >= 0),
  counts INTEGER NOT NULL DEFAULT 0, note TEXT NOT NULL DEFAULT '',
  CHECK (is_open IS NOT NULL OR (closed_at IS NOT NULL AND closed_by IS NOT NULL AND expected IS NOT NULL AND counted IS NOT NULL)));
CREATE TABLE cash_moves (
  id INTEGER PRIMARY KEY, shift_id INTEGER REFERENCES shifts(id),      -- NULL: kasir belum dibuka
  at INTEGER NOT NULL, day TEXT NOT NULL,
  kind INTEGER NOT NULL CHECK (kind IN (0, 1, 2, 3, 4, 5)),  -- 0 Penjualan, 1 Cicilan, 2 Uang masuk, 3 Uang keluar, 4 Batal, 5 Retur
  amount INTEGER NOT NULL CHECK (amount <> 0),               -- negatif: keluar dari laci
  sale_id INTEGER REFERENCES sales(id), return_id INTEGER REFERENCES returns(id),
  customer_id INTEGER REFERENCES customers(id), note TEXT NOT NULL DEFAULT '',
  user_id INTEGER NOT NULL REFERENCES users(id), approved_by INTEGER REFERENCES users(id));
CREATE INDEX cash_shift ON cash_moves(shift_id, kind);
CREATE INDEX cash_sale ON cash_moves(sale_id) WHERE sale_id IS NOT NULL;

-- Buku kasbon, retur, dan laci hanya bisa ditambah. Kasir yang sudah ditutup tidak berubah lagi.
CREATE TRIGGER returns_no_update BEFORE UPDATE ON returns BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER returns_no_delete BEFORE DELETE ON returns BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER return_lines_no_update BEFORE UPDATE ON return_lines BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER return_lines_no_delete BEFORE DELETE ON return_lines BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER debt_entries_no_update BEFORE UPDATE ON debt_entries BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER debt_entries_no_delete BEFORE DELETE ON debt_entries BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER cash_moves_no_update BEFORE UPDATE ON cash_moves BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER cash_moves_no_delete BEFORE DELETE ON cash_moves BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER shifts_closed BEFORE UPDATE ON shifts WHEN OLD.is_open IS NULL BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER shifts_opening BEFORE UPDATE OF opened_at, opened_day, opened_by, opening ON shifts BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER shifts_no_delete BEFORE DELETE ON shifts BEGIN SELECT RAISE(ABORT, 'immutable'); END;
CREATE TRIGGER customers_no_delete BEFORE DELETE ON customers BEGIN SELECT RAISE(ABORT, 'immutable'); END;
