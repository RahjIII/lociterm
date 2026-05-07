-- Run this script to clean up some of the obviously bogus gamedb suggestions.
-- sqlite3 lociterm.db < thisfile.sql

.bail on
BEGIN;

drop table if exists marked;
create temp table marked ( game int );

insert into marked 
select id from gamedb 
where 
last_connection is NULL AND
last_mssp is NULL AND
status not in (1,5,6);

insert into marked 
select id from gamedb WHERE
(id not in (select game from locators));

DELETE FROM MSSP WHERE GAME 
in (select * from marked);

DELETE FROM MSSP_HISTORY WHERE GAME 
in (select * from marked);

DELETE FROM GREETING WHERE GAME
in (select * from marked);

DELETE FROM TELOPTS WHERE GAME
in (select * from marked);

DELETE FROM SCAN WHERE GAME
in (select * from marked);

DELETE FROM LOCATORS WHERE GAME 
in (select * from marked);

DELETE FROM GAMEDB WHERE ID 
in (select * from marked);

drop table if exists marked;

COMMIT;
VACUUM;
