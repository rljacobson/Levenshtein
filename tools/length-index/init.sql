CREATE FUNCTION bounded_edit_dist_t RETURNS INTEGER SONAME 'libdamlev.so';
CREATE FUNCTION bounded_edit_dist RETURNS INTEGER SONAME 'libdamlev.so';
CREATE DATABASE demo CHARACTER SET utf8mb4;
USE demo;
CREATE TABLE streets (
  id   INT UNSIGNED NOT NULL AUTO_INCREMENT PRIMARY KEY,
  name VARCHAR(100) NOT NULL
) ENGINE=InnoDB;
LOAD DATA INFILE '/var/lib/mysql-files/streets.txt' INTO TABLE streets LINES TERMINATED BY '\n' (name);
-- The lower-case copy that searches compare against, its length in bytes, and the index on both.
ALTER TABLE streets
  ADD COLUMN name_lc VARCHAR(100) AS (LOWER(name)) STORED NOT NULL,
  ADD COLUMN len SMALLINT UNSIGNED AS (OCTET_LENGTH(LOWER(name))) STORED NOT NULL,
  ADD KEY ix_len_name_lc (len, name_lc);
ANALYZE TABLE streets;
