-- Run this one time to update a version 260504 database to a version 261117 database
-- sqlite3 lociterm.db < thisfile.sql
.bail on

BEGIN;

-- Update the mssp_history table.
.print Update MSSP_HISTORY table.

ALTER TABLE MSSP_HISTORY ADD COLUMN NOTABLE INTEGER NOT NULL DEFAULT 0;

-- add the dbversion to the table.
INSERT INTO DBVERSION ("VERSION") VALUES ( 261117 );
.print DB updated to 261117.

COMMIT;

-- Recover space from deleted entries.
.print Recover space from deleted entries.
VACUUM;

