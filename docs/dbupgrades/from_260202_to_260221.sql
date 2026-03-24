-- Run this one time to update a version 260202 database to a version 260221 database
-- sqlite3 lociterm.db < thisfile.sql
.bail on

BEGIN;


-- Add a status of "Merged" to the definitions;
.print Update gamedbstatus definition

INSERT INTO GAMEDBSTATUS (ID,STATUS) VALUES (7,"Merged");

-- Convert gamedb into the new format by renaming and recreating.
.print Create new gamedb definition.

PRAGMA foreign_keys = OFF;
ALTER TABLE GAMEDB RENAME TO GAMEDB_ORIG;

CREATE TABLE GAMEDB_NEW ( 
 ID INTEGER NOT NULL PRIMARY KEY AUTOINCREMENT, 
 STATUS INTEGER, 
 MERGED_WITH INTEGER DEFAULT NULL,
 HOST TEXT NOT NULL, 
 NAME TEXT, 
 DEFAULT_GAME INTEGER NOT NULL DEFAULT 0, 
 CREATED DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP, 
 LAST_CONNECTION DATETIME, 
 LAST_MSSP DATETIME,
 LAST_MSSP_ID INTEGER DEFAULT NULL,
 GAME_UPDATED DATETIME, 
 WEBSITE TEXT, 
 ICON TEXT, 
 FOREIGN KEY(STATUS) REFERENCES GAMEDBSTATUS(ID),
 FOREIGN KEY(LAST_MSSP_ID) REFERENCES MSSP(ID)
);

.print Copy from old gamedb to new gamedb

INSERT INTO GAMEDB_NEW (
	ID, 
	STATUS,
	MERGED_WITH,
	HOST,
	NAME, 
	DEFAULT_GAME,
	CREATED,
	LAST_CONNECTION, 
	LAST_MSSP, 
	LAST_MSSP_ID,
	GAME_UPDATED,
	WEBSITE, 
	ICON
)
SELECT 
	ID, 
	STATUS,
	NULL as MERGED_WITH,
	HOST,
	NAME, 
	DEFAULT_GAME,
	CREATED,
	LAST_CONNECTION, 
	LAST_MSSP,
	NULL as LAST_MSSP_ID,
	GAME_UPDATED,
	WEBSITE, 
	ICON
	FROM GAMEDB_ORIG
;


-- Create the locators table.
.print Create new locators table.

CREATE TABLE IF NOT EXISTS LOCATORS (
  GAME INTEGER NOT NULL,
  STATUS INTEGER NOT NULL DEFAULT 2,
  PRIORITY INTEGER DEFAULT 100,
  URL TEXT,
  SUGGESTED_BY TEXT,
  LAST_USED DATETIME,
  UNIQUE(GAME,URL) ON CONFLICT IGNORE,
  FOREIGN KEY(GAME) REFERENCES GAMEDB(ID)
  FOREIGN KEY(STATUS) REFERENCES GAMEDBSTATUS(ID)
);

CREATE INDEX LOCATORS_IDX ON LOCATORS (URL);

-- copy old port data to new endpoint table
.print Populate locators table

-- Insert the telnet-ssl urls 
INSERT OR IGNORE INTO LOCATORS (GAME, STATUS, PRIORITY, URL, SUGGESTED_BY)
SELECT
	ID AS GAME,
	STATUS,
	110 AS PRIORITY,
	format("telnets://%s:%d",host,port) AS URL,
	SUGGESTED_BY
FROM (
	SELECT ID, STATUS, HOST, PORT, SUGGESTED_BY FROM GAMEDB_ORIG
	WHERE
	SSL IS 1
);

-- Insert the telnet urls 
INSERT OR IGNORE INTO LOCATORS (GAME, STATUS, PRIORITY, URL, SUGGESTED_BY)
SELECT
	ID AS GAME,
	STATUS,
	100 AS PRIORITY,
	format("telnet://%s:%d",host,port) AS URL,
	SUGGESTED_BY
FROM (
	SELECT ID, STATUS, HOST, PORT, SUGGESTED_BY FROM GAMEDB_ORIG
	WHERE
	SSL IS 0
);

-- Insert the telnet-ssl urls from the learned MSSP entries
INSERT OR IGNORE INTO LOCATORS (GAME, STATUS, PRIORITY, URL, SUGGESTED_BY)
SELECT
	ID AS GAME,
	STATUS,
	105 AS PRIORITY,
	format("telnets://%s:%d",host,mport) as URL,
	"MSSP-SSL ENTRY" as SUGGESTED_BY
FROM (
	SELECT DISTINCT
		g.ID AS ID,
		g.STATUS as STATUS,
		g.SUGGESTED_BY as SUGGESTED_BY,
		g.HOST AS HOST,
		CAST(json_extract(m.mssp,'$.SSL') as INTEGER) AS mport
	FROM GAMEDB_ORIG as g
	LEFT JOIN MSSP AS m ON m.GAME = g.ID
	where
		(mport > 1) and (mport < 65535)
);


-- Insert the telnet urls from the learned MSSP entries
INSERT OR IGNORE INTO LOCATORS (GAME, STATUS, PRIORITY, URL, SUGGESTED_BY)
SELECT
	ID AS GAME,
	STATUS,
	95 AS PRIORITY,
	format("telnet://%s:%d",host,mport) as URL,
	"MSSP-PORT ENTRY" as SUGGESTED_BY
FROM (
	SELECT DISTINCT
		g.ID AS ID,
		g.HOST AS HOST,
		g.STATUS as STATUS,
		g.SUGGESTED_BY as SUGGESTED_BY,
		CAST(json_extract(m.mssp,'$.PORT') as INTEGER) AS mport
	FROM GAMEDB_ORIG as g
	LEFT JOIN MSSP AS m ON m.GAME = g.ID
	where
		(mport > 1) and (mport < 65535)
);

-- delete redacted endpoints that are duplicates of allowed endpoints
.print Remove duplicate redacted endpoints

delete from locators where
url in (
	select url from locators
	group by url
	having (count(url) > 1) and (MIN(status) == 1)
) AND
status == 6;



-- Remove any game that didnt end up with any endpoints.
.print Remove game definitions that have no endpoints

delete from gamedb_new
where id not in (
	select game from locators
);

-- swap in new gamedb table
.print Swap in new gamedb table

ALTER TABLE GAMEDB_ORIG RENAME TO GAMEDB;
DROP TABLE GAMEDB;
ALTER TABLE GAMEDB_NEW RENAME TO GAMEDB;
PRAGMA foreign_keys = ON;

-- clean up dangling mssp entries
.print Remove dangling MSSP entries
DELETE FROM MSSP WHERE
GAME NOT IN (SELECT ID FROM GAMEDB);

.print Remove dangling GREETING entries
DELETE FROM GREETING WHERE
GAME NOT IN (SELECT ID FROM GAMEDB);

.print Remove dangling TELOPTS entries
DELETE FROM TELOPTS WHERE
GAME NOT IN (SELECT ID FROM GAMEDB);

.print Remove dangling SCAN entries
DELETE FROM SCAN WHERE
GAME NOT IN (SELECT ID FROM GAMEDB);

-- Update new last_mssp_id column;
.print Freshen gamedb last_mssp_id;
update GAMEDB
set last_mssp_id = (
	select id from (
		select MAX(CREATED), id from mssp where game is gamedb.ID
	)
) WHERE (
	last_mssp is not NULL
);

-- add the dbversion to the table.
INSERT INTO DBVERSION ("VERSION") VALUES ( 260221 );
.print DB updated to 260221.

COMMIT;
