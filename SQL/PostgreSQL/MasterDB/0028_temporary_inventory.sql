-- Inventario temporario do personagem (resultados de cubos/caixas e da extracao ainda nao recolhidos): mesmo formato do
-- inventory_data (struct _RTCharacterInventoryInfo). NULL = vazio. No login o WorldSvr devolve os itens para o inventario.
ALTER TABLE characters ADD COLUMN IF NOT EXISTS temporary_inventory_data BYTEA;
