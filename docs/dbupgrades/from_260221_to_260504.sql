-- Run this one time to update a version 260221 database to a version 260504 database
-- sqlite3 lociterm.db < thisfile.sql
.bail on

BEGIN;

-- Create the locators table.
.print Create new MSSP_HISTORY table.

CREATE TABLE IF NOT EXISTS MSSP_HISTORY (
  GAME INTEGER NOT NULL,
  CREATED DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
  DELTA JSONB, 
  FOREIGN KEY(GAME) REFERENCES GAMEDB(ID) 
);

-- Remove old MSSP entries.
.print Remove old MSSP entries.
DELETE FROM MSSP WHERE ID NOT IN (
  select last_mssp_id from gamedb where last_mssp_id is not null
);

-- add the dbversion to the table.
INSERT INTO DBVERSION ("VERSION") VALUES ( 260504 );
.print DB updated to 260504.

COMMIT;

-- Recover space from deleted entries.
.print Recover space from deleted entries.
VACUUM;

