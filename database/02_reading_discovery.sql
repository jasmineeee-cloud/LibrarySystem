-- Optional additive module. Select the existing database before executing.
-- This script does not reinitialize the business schema.
CREATE TABLE IF NOT EXISTS reading_settings (
 reader_id BIGINT NOT NULL PRIMARY KEY,
 keywords VARCHAR(500) NOT NULL DEFAULT '',
 FOREIGN KEY (reader_id) REFERENCES readers(id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
CREATE TABLE IF NOT EXISTS reading_categories (
 reader_id BIGINT NOT NULL,
 category_id INT NOT NULL,
 PRIMARY KEY(reader_id,category_id),
 FOREIGN KEY (reader_id) REFERENCES readers(id),
 FOREIGN KEY (category_id) REFERENCES book_categories(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
CREATE TABLE IF NOT EXISTS reading_feedback (
 reader_id BIGINT NOT NULL,
 book_id BIGINT NOT NULL,
 verdict ENUM('interested','hidden') NOT NULL,
 updated_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
 PRIMARY KEY(reader_id,book_id),
 FOREIGN KEY (reader_id) REFERENCES readers(id),
 FOREIGN KEY (book_id) REFERENCES books(id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
