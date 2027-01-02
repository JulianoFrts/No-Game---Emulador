/* Itens Artesao/Mestre (meister.enc): para cada grau de criacao do item, as opcoes prontas que ele pode ter.
 * name_color_type: 1 Artesao, 2 Artesao especial, 3 Mestre. */
RUNTIME_DATA_TYPE_BEGIN(MasterCraft, "meister.meister_item", 48)
    RUNTIME_DATA_PROPERTY(Int32, Grade, "grade")
    RUNTIME_DATA_TYPE_BEGIN_CHILD(MasterCraftOption, "meister_option", 96)
        RUNTIME_DATA_PROPERTY(Int32, OptionID, "id")
        RUNTIME_DATA_PROPERTY(Int32, ColorType, "name_color_type")
        RUNTIME_DATA_TYPE_BEGIN_CHILD(MasterCraftForce, "meister_force", 4)
            RUNTIME_DATA_PROPERTY(Int32, Code, "code")
            RUNTIME_DATA_PROPERTY(Int32, Value, "value")
        RUNTIME_DATA_TYPE_END_CHILD(MasterCraftForce, 4)
    RUNTIME_DATA_TYPE_END_CHILD(MasterCraftOption, 96)
RUNTIME_DATA_TYPE_END(MasterCraft)
RUNTIME_DATA_TYPE_INDEX(MasterCraft, Int32, Grade)
