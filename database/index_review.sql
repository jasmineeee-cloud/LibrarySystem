-- Read-only index review. Select your intended database in Workbench first.
-- No ALTER, CREATE, DROP or data updates are executed by this file.
SELECT DATABASE();
SHOW INDEX FROM loans;
EXPLAIN SELECT id FROM loans WHERE copy_id=1 AND returned_at IS NULL;
EXPLAIN SELECT id FROM loans WHERE active_copy_id=1;
-- active_copy_id already has uq_one_active_loan_per_copy in schema version 2.
-- Leading-percent keyword search is not made faster simply by adding a B-tree index.
-- The tested candidate (copy_id,returned_at) was NOT added to production schema.
