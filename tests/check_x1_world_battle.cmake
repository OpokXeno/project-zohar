# Starts a battle from a field place in a hidden step run of the program and has the game write
# what each world layer gives to the log: the battle layers give shapes for the units and the
# stage, and the field's layers are unavailable. Needs -DPROGRAM=<zohar> -DPACK=<main.zpk>
# -DOUT=<folder>. Prints "skipped" and stops when the pack is absent.
if(NOT EXISTS "${PACK}")
    message("skipped: ${PACK} does not exist")
    return()
endif()
set(_data "${OUT}/x1_world_battle")
file(REMOVE_RECURSE "${_data}")
file(MAKE_DIRECTORY "${_data}")
set(ENV{SDL_AUDIODRIVER} dummy)
execute_process(COMMAND "${PROGRAM}" --game x1 --pack "${PACK}" --data-dir "${_data}" --hidden --step --frames 920
                        --game-arg scene=cf0260 --debug-action "@ready x1.battle think=1 set=1"
                        --debug-action "@900 x1.world_measure"
                OUTPUT_VARIABLE _log ERROR_VARIABLE _log RESULT_VARIABLE _result TIMEOUT 600)
file(WRITE "${_data}/log.txt" "${_log}")
if(NOT _result EQUAL 0)
    message(FATAL_ERROR "the run ended with ${_result}; log in ${_data}/log.txt")
endif()
foreach(_layer x1.battle_units x1.battle_stage x1.actors x1.lights x1.skeletons)
    string(REGEX MATCH "world layer ${_layer}: ([0-9]+) shapes" _found "${_log}")
    if(NOT _found OR CMAKE_MATCH_1 LESS 1)
        message(FATAL_ERROR "the layer ${_layer} gave no shapes in the battle; log in ${_data}/log.txt")
    endif()
    message("${_layer}: ${CMAKE_MATCH_1} shapes")
endforeach()
string(REGEX MATCH "world layer x1.battle_units: ([0-9]+) shapes" _found "${_log}")
if(CMAKE_MATCH_1 LESS 6)
    message(FATAL_ERROR "fewer than two units in the battle: ${CMAKE_MATCH_1} shapes")
endif()
if(NOT _log MATCHES "world layer x1.walk_mesh: unavailable now")
    message(FATAL_ERROR "the walk mesh layer should be unavailable in a battle")
endif()
