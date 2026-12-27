cmake_minimum_required(VERSION 3.28)

target_sources(${MODULE_NAME} PRIVATE
    "Dialogue.cpp"
    "DialogueCheck.cpp"
    "DialogueAsm.cpp"
    "DialogueCode.cpp"
    "DialogueProgram.cpp"
    "DialogueRead.cpp"
    "DialogueRules.cpp"
    "DialogueYaml.cpp"
)
