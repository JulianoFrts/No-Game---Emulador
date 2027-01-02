ALTER TABLE cashshop_tab
    ADD COLUMN IF NOT EXISTS display_order smallint CHECK (display_order BETWEEN 0 AND 5);
