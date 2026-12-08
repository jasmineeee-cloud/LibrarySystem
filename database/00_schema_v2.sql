-- Schema version 2. Import only into a NEW EMPTY database.
CREATE DATABASE IF NOT EXISTS library_db CHARACTER SET utf8mb4 COLLATE utf8mb4_0900_ai_ci;
USE library_db;
SET NAMES utf8mb4;
SET FOREIGN_KEY_CHECKS=0;
CREATE TABLE `schema_info` (
  `id` tinyint(4) NOT NULL,
  `version` int(11) NOT NULL,
  `initialized_at` timestamp NOT NULL DEFAULT CURRENT_TIMESTAMP,
  PRIMARY KEY (`id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

CREATE TABLE `reader_types` (
  `id` int(11) NOT NULL,
  `name` varchar(30) NOT NULL,
  `max_loans` int(11) NOT NULL,
  `loan_days` int(11) NOT NULL,
  `max_renewals` int(11) NOT NULL,
  `renewal_days` int(11) NOT NULL,
  `max_reservations` int(11) NOT NULL DEFAULT '3',
  `valid_years` int(11) NOT NULL DEFAULT '2',
  `remarks` varchar(255) NOT NULL DEFAULT '',
  `fine_rate` decimal(8,2) NOT NULL DEFAULT '0.10',
  PRIMARY KEY (`id`),
  UNIQUE KEY `name` (`name`),
  CONSTRAINT `reader_types_chk_1` CHECK (((`max_loans` > 0) and (`loan_days` > 0) and (`max_renewals` >= 0) and (`renewal_days` > 0) and (`max_reservations` > 0)))
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

CREATE TABLE `users` (
  `id` bigint(20) NOT NULL AUTO_INCREMENT,
  `username` varchar(50) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
  `password_hash` varchar(255) CHARACTER SET ascii COLLATE ascii_general_ci NOT NULL,
  `role` enum('admin','reader') NOT NULL,
  `status` enum('active','disabled') NOT NULL DEFAULT 'active',
  `created_at` timestamp NOT NULL DEFAULT CURRENT_TIMESTAMP,
  PRIMARY KEY (`id`),
  UNIQUE KEY `username` (`username`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

CREATE TABLE `readers` (
  `id` bigint(20) NOT NULL AUTO_INCREMENT,
  `user_id` bigint(20) NOT NULL,
  `reader_type_id` int(11) NOT NULL,
  `reader_no` varchar(30) NOT NULL,
  `name` varchar(50) NOT NULL,
  `department` varchar(100) NOT NULL,
  `email` varchar(120) DEFAULT NULL,
  `valid_until` date NOT NULL,
  `status` enum('active','suspended','closed') NOT NULL DEFAULT 'active',
  `created_at` timestamp NOT NULL DEFAULT CURRENT_TIMESTAMP,
  `gender` varchar(12) NOT NULL DEFAULT '未填写',
  `phone` varchar(30) NOT NULL DEFAULT '',
  `address` varchar(255) NOT NULL DEFAULT '',
  `card_date` date DEFAULT NULL,
  `remarks` varchar(255) NOT NULL DEFAULT '',
  PRIMARY KEY (`id`),
  UNIQUE KEY `user_id` (`user_id`),
  UNIQUE KEY `reader_no` (`reader_no`),
  KEY `reader_type_id` (`reader_type_id`),
  CONSTRAINT `readers_ibfk_1` FOREIGN KEY (`user_id`) REFERENCES `users` (`id`) ON DELETE RESTRICT,
  CONSTRAINT `readers_ibfk_2` FOREIGN KEY (`reader_type_id`) REFERENCES `reader_types` (`id`) ON DELETE RESTRICT
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

CREATE TABLE `book_categories` (
  `id` int(11) NOT NULL,
  `name` varchar(50) NOT NULL,
  `keywords` varchar(255) NOT NULL DEFAULT '',
  `remarks` varchar(255) NOT NULL DEFAULT '',
  PRIMARY KEY (`id`),
  UNIQUE KEY `name` (`name`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

CREATE TABLE `books` (
  `id` bigint(20) NOT NULL AUTO_INCREMENT,
  `catalog_no` varchar(30) NOT NULL,
  `title` varchar(150) NOT NULL,
  `author` varchar(100) NOT NULL,
  `publisher` varchar(100) NOT NULL,
  `publication_date` date DEFAULT NULL,
  `category_id` int(11) NOT NULL,
  `keywords` varchar(255) DEFAULT NULL,
  `status` enum('active','withdrawn') NOT NULL DEFAULT 'active',
  `created_at` timestamp NOT NULL DEFAULT CURRENT_TIMESTAMP,
  `price` decimal(10,2) DEFAULT NULL,
  `page_count` int(11) DEFAULT NULL,
  `remarks` varchar(255) NOT NULL DEFAULT '',
  PRIMARY KEY (`id`),
  UNIQUE KEY `catalog_no` (`catalog_no`),
  KEY `idx_books_title` (`title`),
  KEY `idx_books_author` (`author`),
  KEY `category_id` (`category_id`),
  CONSTRAINT `books_ibfk_1` FOREIGN KEY (`category_id`) REFERENCES `book_categories` (`id`) ON DELETE RESTRICT
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

CREATE TABLE `book_copies` (
  `id` bigint(20) NOT NULL AUTO_INCREMENT,
  `book_id` bigint(20) NOT NULL,
  `barcode` varchar(40) NOT NULL,
  `shelf_location` varchar(50) NOT NULL,
  `status` enum('circulating','maintenance','lost','withdrawn') NOT NULL DEFAULT 'circulating',
  `acquired_on` date NOT NULL,
  PRIMARY KEY (`id`),
  UNIQUE KEY `barcode` (`barcode`),
  KEY `idx_copies_book_status` (`book_id`,`status`),
  CONSTRAINT `book_copies_ibfk_1` FOREIGN KEY (`book_id`) REFERENCES `books` (`id`) ON DELETE RESTRICT
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

CREATE TABLE `loans` (
  `id` bigint(20) NOT NULL AUTO_INCREMENT,
  `reader_id` bigint(20) NOT NULL,
  `copy_id` bigint(20) NOT NULL,
  `borrowed_at` datetime NOT NULL,
  `due_at` datetime NOT NULL,
  `returned_at` datetime DEFAULT NULL,
  `renewal_count` int(11) NOT NULL DEFAULT '0',
  `active_copy_id` bigint(20) GENERATED ALWAYS AS ((case when (`returned_at` is null) then `copy_id` else NULL end)) STORED,
  `fine_rate` decimal(8,2) NOT NULL DEFAULT '0.10',
  `remarks` varchar(255) NOT NULL DEFAULT '',
  PRIMARY KEY (`id`),
  UNIQUE KEY `uq_one_active_loan_per_copy` (`active_copy_id`),
  KEY `idx_loans_reader_returned` (`reader_id`,`returned_at`),
  KEY `idx_loans_returned_due` (`returned_at`,`due_at`),
  KEY `copy_id` (`copy_id`),
  CONSTRAINT `loans_ibfk_1` FOREIGN KEY (`reader_id`) REFERENCES `readers` (`id`) ON DELETE RESTRICT,
  CONSTRAINT `loans_ibfk_2` FOREIGN KEY (`copy_id`) REFERENCES `book_copies` (`id`) ON DELETE RESTRICT,
  CONSTRAINT `loans_chk_1` CHECK ((`due_at` > `borrowed_at`)),
  CONSTRAINT `loans_chk_2` CHECK (((`returned_at` is null) or (`returned_at` >= `borrowed_at`))),
  CONSTRAINT `loans_chk_3` CHECK ((`renewal_count` >= 0))
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

CREATE TABLE `reservations` (
  `id` bigint(20) NOT NULL AUTO_INCREMENT,
  `reader_id` bigint(20) NOT NULL,
  `book_id` bigint(20) NOT NULL,
  `status` enum('waiting','notified','fulfilled','cancelled','expired') NOT NULL DEFAULT 'waiting',
  `reserved_at` datetime NOT NULL DEFAULT CURRENT_TIMESTAMP,
  `pickup_deadline` datetime DEFAULT NULL,
  `closed_at` datetime DEFAULT NULL,
  `active_reader_id` bigint(20) GENERATED ALWAYS AS ((case when (`status` in (_utf8mb4'waiting',_utf8mb4'notified')) then `reader_id` else NULL end)) STORED,
  `active_book_id` bigint(20) GENERATED ALWAYS AS ((case when (`status` in (_utf8mb4'waiting',_utf8mb4'notified')) then `book_id` else NULL end)) STORED,
  PRIMARY KEY (`id`),
  UNIQUE KEY `uq_active_reservation` (`active_reader_id`,`active_book_id`),
  KEY `idx_reservation_queue` (`book_id`,`status`,`reserved_at`,`id`),
  KEY `reader_id` (`reader_id`),
  CONSTRAINT `reservations_ibfk_1` FOREIGN KEY (`reader_id`) REFERENCES `readers` (`id`) ON DELETE RESTRICT,
  CONSTRAINT `reservations_ibfk_2` FOREIGN KEY (`book_id`) REFERENCES `books` (`id`) ON DELETE RESTRICT,
  CONSTRAINT `reservations_chk_1` CHECK (((`pickup_deadline` is null) or (`pickup_deadline` >= `reserved_at`))),
  CONSTRAINT `reservations_chk_2` CHECK (((`closed_at` is null) or (`closed_at` >= `reserved_at`)))
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

CREATE TABLE `announcements` (
  `id` bigint(20) NOT NULL AUTO_INCREMENT,
  `title` varchar(150) NOT NULL,
  `body` text NOT NULL,
  `department` varchar(100) NOT NULL DEFAULT '',
  `author_id` bigint(20) DEFAULT NULL,
  `created_at` datetime NOT NULL DEFAULT CURRENT_TIMESTAMP,
  PRIMARY KEY (`id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

CREATE TABLE `messages` (
  `id` bigint(20) NOT NULL AUTO_INCREMENT,
  `user_id` bigint(20) NOT NULL,
  `title` varchar(150) NOT NULL,
  `body` text NOT NULL,
  `is_read` tinyint(1) NOT NULL DEFAULT '0',
  `created_at` datetime NOT NULL DEFAULT CURRENT_TIMESTAMP,
  PRIMARY KEY (`id`),
  KEY `user_id` (`user_id`,`is_read`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

CREATE TABLE `library_sources` (
  `id` int(11) NOT NULL AUTO_INCREMENT,
  `name` varchar(100) NOT NULL,
  `url` varchar(1000) NOT NULL,
  `allowed_users` varchar(1000) NOT NULL DEFAULT '*',
  `allowed_ips` varchar(1000) NOT NULL DEFAULT '127.0.0.1,::1',
  `enabled` tinyint(1) NOT NULL DEFAULT '1',
  PRIMARY KEY (`id`),
  UNIQUE KEY `name` (`name`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

CREATE ALGORITHM=UNDEFINED SQL SECURITY DEFINER VIEW `v_book_catalog` AS select `b`.`id` AS `book_id`,`b`.`catalog_no` AS `catalog_no`,`b`.`title` AS `title`,`b`.`author` AS `author`,`b`.`publisher` AS `publisher`,`bc`.`name` AS `category`,`b`.`status` AS `status`,count(`c`.`id`) AS `total_copies`,coalesce(sum((case when ((`c`.`status` = 'circulating') and (`l`.`id` is null) and (`b`.`status` = 'active')) then 1 else 0 end)),0) AS `available_copies`,count(`l`.`id`) AS `borrowed_copies` from (((`books` `b` join `book_categories` `bc` on((`bc`.`id` = `b`.`category_id`))) left join `book_copies` `c` on((`c`.`book_id` = `b`.`id`))) left join `loans` `l` on(((`l`.`copy_id` = `c`.`id`) and (`l`.`returned_at` is null)))) group by `b`.`id`,`b`.`catalog_no`,`b`.`title`,`b`.`author`,`b`.`publisher`,`bc`.`name`,`b`.`status`;

CREATE ALGORITHM=UNDEFINED SQL SECURITY DEFINER VIEW `v_current_loans` AS select `l`.`id` AS `loan_id`,`r`.`reader_no` AS `reader_no`,`r`.`name` AS `reader_name`,`b`.`title` AS `title`,`c`.`barcode` AS `barcode`,`l`.`borrowed_at` AS `borrowed_at`,`l`.`due_at` AS `due_at`,`l`.`renewal_count` AS `renewal_count`,(case when (`l`.`due_at` < now()) then 'overdue' else 'borrowing' end) AS `loan_status`,greatest((to_days(curdate()) - to_days(cast(`l`.`due_at` as date))),0) AS `overdue_days` from (((`loans` `l` join `readers` `r` on((`r`.`id` = `l`.`reader_id`))) join `book_copies` `c` on((`c`.`id` = `l`.`copy_id`))) join `books` `b` on((`b`.`id` = `c`.`book_id`))) where (`l`.`returned_at` is null);

CREATE ALGORITHM=UNDEFINED SQL SECURITY DEFINER VIEW `v_reader_summary` AS select `r`.`id` AS `reader_id`,`r`.`reader_no` AS `reader_no`,`r`.`name` AS `name`,`rt`.`name` AS `reader_type`,`r`.`status` AS `status`,`r`.`valid_until` AS `valid_until`,`rt`.`max_loans` AS `max_loans`,`rt`.`loan_days` AS `loan_days`,`rt`.`max_renewals` AS `max_renewals`,`rt`.`renewal_days` AS `renewal_days`,`rt`.`max_reservations` AS `max_reservations`,count(`l`.`id`) AS `active_loans`,coalesce(sum((case when (`l`.`due_at` < now()) then 1 else 0 end)),0) AS `overdue_loans` from ((`readers` `r` join `reader_types` `rt` on((`rt`.`id` = `r`.`reader_type_id`))) left join `loans` `l` on(((`l`.`reader_id` = `r`.`id`) and (`l`.`returned_at` is null)))) group by `r`.`id`,`r`.`reader_no`,`r`.`name`,`rt`.`name`,`r`.`status`,`r`.`valid_until`,`rt`.`max_loans`,`rt`.`loan_days`,`rt`.`max_renewals`,`rt`.`renewal_days`,`rt`.`max_reservations`;

CREATE ALGORITHM=UNDEFINED SQL SECURITY DEFINER VIEW `v_reservation_queue` AS select `rs`.`id` AS `reservation_id`,`r`.`reader_no` AS `reader_no`,`r`.`name` AS `reader_name`,`b`.`title` AS `title`,`rs`.`status` AS `status`,`rs`.`reserved_at` AS `reserved_at`,`rs`.`pickup_deadline` AS `pickup_deadline`,row_number() OVER (PARTITION BY `rs`.`book_id` ORDER BY `rs`.`reserved_at`,`rs`.`id` )  AS `queue_position` from ((`reservations` `rs` join `readers` `r` on((`r`.`id` = `rs`.`reader_id`))) join `books` `b` on((`b`.`id` = `rs`.`book_id`))) where (`rs`.`status` in ('waiting','notified'));

SET FOREIGN_KEY_CHECKS=1;

CREATE TABLE audit_log(id BIGINT PRIMARY KEY AUTO_INCREMENT,actor_id BIGINT NOT NULL,action VARCHAR(64) NOT NULL,object_ref VARCHAR(64) NOT NULL,outcome VARCHAR(16) NOT NULL DEFAULT 'success',created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,INDEX idx_audit_time(created_at,id),INDEX idx_audit_actor(actor_id,created_at)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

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
