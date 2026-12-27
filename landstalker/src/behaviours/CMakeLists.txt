cmake_minimum_required(VERSION 3.28)

target_sources(${MODULE_NAME} PRIVATE
    "Behaviours.cpp"
    "BehaviourYamlConverter.cpp"
    "Conditions.cpp"
    "InputPlayback.cpp"
    "ConditionCode.cpp"
    "CodeTemplates.cpp"
)
