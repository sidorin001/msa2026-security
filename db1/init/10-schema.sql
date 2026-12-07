CREATE TABLE groups (
    id INTEGER PRIMARY KEY CHECK (id > 0),
    name TEXT NOT NULL
);
INSERT INTO groups (id, name) VALUES
    (1, 'Group 1'), (2, 'Group 2'), (3, 'Group 3'), (4, 'Group 4');

ALTER TABLE groups ADD COLUMN owner_id UUID;
UPDATE groups SET owner_id = CASE WHEN id <= 2 THEN '11111111-1111-4111-8111-111111111111'::uuid ELSE '22222222-2222-4222-8222-222222222222'::uuid END;
ALTER TABLE groups ALTER COLUMN owner_id SET NOT NULL;
CREATE INDEX groups_owner_idx ON groups(owner_id);
