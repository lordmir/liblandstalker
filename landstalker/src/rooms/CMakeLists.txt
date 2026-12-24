cmake_minimum_required(VERSION 3.28)

target_sources(${MODULE_NAME} PRIVATE
    "Chests.cpp"
    "Entity.cpp"
    "Flags.cpp"
    "Room.cpp"
    "RoomDialogueTable.cpp"
    "RoomActionCode.cpp"
    "RoomActions.cpp"
    "RoomIndexMap.cpp"
    "ViewMasks.cpp"
    "WarpList.cpp"
)
