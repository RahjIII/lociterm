-- Run this one time to update a version 260504 database to a version 261117 database
-- sqlite3 lociterm.db < thisfile.sql
.bail on

-- add write ahead locking pragma
.print Enable Write Ahead Locking
PRAGMA journal_mode = WAL;

BEGIN;

-- add gmcp SUPPORTS table
.print Add SUPPORTS table
CREATE TABLE IF NOT EXISTS SUPPORTS (
 GAME INTEGER NOT NULL,
 MODULE TEXT,
 FOREIGN KEY(GAME) REFERENCES GAMEDB(ID) 
);

-- add gmcp SUPPORTS index
.print Add SUPPORTS index

CREATE INDEX IF NOT EXISTS SUPPORTS_IDX 
 ON SUPPORTS (MODULE) 
;

-- add the dbversion to the table.
INSERT INTO DBVERSION ("VERSION") VALUES ( 261217 );
.print DB updated to 261217.

COMMIT;

-- Recover space from deleted entries.
.print Recover space from deleted entries.
VACUUM;

