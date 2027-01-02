-- The EP42 item labels mark these aliases as unused. Keep past receipts and durations.
UPDATE blessing_bead_catalog SET active = false WHERE item_id IN (2405, 2406, 3351);
