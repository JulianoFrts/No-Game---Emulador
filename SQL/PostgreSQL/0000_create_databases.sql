-- Run as a PostgreSQL superuser. Non destructive: fails if the databases already exist.
-- The owner role and its password are created outside of this repository.
CREATE DATABASE auth ENCODING 'UTF8' TEMPLATE template0;
CREATE DATABASE master ENCODING 'UTF8' TEMPLATE template0;
