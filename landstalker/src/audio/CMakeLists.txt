cmake_minimum_required(VERSION 3.28)

target_sources(${MODULE_NAME} PRIVATE
    "AudioTablesYaml.cpp"
    "InstrumentParamsYaml.cpp"
    "SoundEventFormat.cpp"
    "SoundEventYaml.cpp"
    "YamlRead.cpp"
    "YmInstrumentYaml.cpp"
)
