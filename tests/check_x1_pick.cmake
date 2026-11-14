# The pick tool in the program, in hidden step runs: in a field place it picks the player at the
# pixel where the Characters layer projects the player's chest, a floor pixel near the player's
# feet, and a pixel of the message window; in a battle an enemy at its chest and a pixel of the
# party's status. A first run of each writes where the character is (x1.actor_pixel), a second
# run picks there at the same frame (step runs are the same each time) and the log lines are
# checked. Needs -DPROGRAM=<zohar> -DPACK=<main.zpk> -DOUT=<folder>. Prints "skipped" and stops
# when the pack is absent.
if(NOT EXISTS "${PACK}")
    message("skipped: ${PACK} does not exist")
    return()
endif()
set(ENV{SDL_AUDIODRIVER} dummy)

# run(NAME FRAMES args...): one hidden step run, its log in _log.
function(run name frames)
    set(_data "${OUT}/x1_pick_${name}")
    file(REMOVE_RECURSE "${_data}")
    file(MAKE_DIRECTORY "${_data}")
    execute_process(COMMAND "${PROGRAM}" --game x1 --pack "${PACK}" --data-dir "${_data}" --hidden --step
                            --frames ${frames} --set ui.language=en ${ARGN}
                    OUTPUT_VARIABLE _out ERROR_VARIABLE _out RESULT_VARIABLE _result TIMEOUT 600)
    file(WRITE "${_data}/log.txt" "${_out}")
    if(NOT _result EQUAL 0)
        message(FATAL_ERROR "the run ${name} ended with ${_result}; log in ${_data}/log.txt")
    endif()
    set(_log "${_out}" PARENT_SCOPE)
endfunction()

# expect(TEXT WHAT): the log holds TEXT (a regular expression).
function(expect pattern what)
    if(NOT _log MATCHES "${pattern}")
        message(FATAL_ERROR "${what}: no line matches '${pattern}'")
    endif()
endfunction()

# The pick lines of the pick at pixel X Y, in _pick.
function(pick_of x y)
    string(FIND "${_log}" "pick: pixel ${x} ${y}," _at)
    if(_at LESS 0)
        message(FATAL_ERROR "no pick at ${x} ${y} in the log")
    endif()
    string(SUBSTRING "${_log}" ${_at} -1 _rest)
    string(FIND "${_rest}" "pick: point" _end)
    string(SUBSTRING "${_rest}" 0 ${_end} _head)
    string(SUBSTRING "${_rest}" ${_end} 80 _point)
    set(_pick "${_head}${_point}" PARENT_SCOPE)
endfunction()

# milli(VALUE OUT): a number written with three decimals, in thousandths.
function(milli value out)
    string(REGEX MATCH "^(-?)([0-9]+)\\.([0-9][0-9][0-9])$" _m "${value}")
    if(NOT _m)
        message(FATAL_ERROR "'${value}' is not a number with three decimals")
    endif()
    math(EXPR _v "${CMAKE_MATCH_2} * 1000 + 1${CMAKE_MATCH_3} - 1000")
    if(CMAKE_MATCH_1)
        math(EXPR _v "0 - ${_v}")
    endif()
    set(${out} ${_v} PARENT_SCOPE)
endfunction()

# ---- A field place ----
run(field_where 412 --game-arg scene=cf0210 --debug-action "@405 x1.actor_pixel slot=-1")
string(REGEX MATCH "actor ([0-9]+) id [0-9a-f]+ at ([-0-9.]+) ([-0-9.]+) ([-0-9.]+): feet at pixel ([0-9]+) ([0-9]+), chest at pixel ([0-9]+) ([0-9]+)"
       _found "${_log}")
if(NOT _found)
    message(FATAL_ERROR "the player's pixel was not written")
endif()
set(_slot ${CMAKE_MATCH_1})
set(_player_y ${CMAKE_MATCH_3})
set(_chest_x ${CMAKE_MATCH_7})
set(_chest_y ${CMAKE_MATCH_8})
math(EXPR _floor_x "${CMAKE_MATCH_5} - 70")
math(EXPR _floor_y "${CMAKE_MATCH_6} - 5")
message("player in slot ${_slot}, chest at ${_chest_x} ${_chest_y}, floor pixel ${_floor_x} ${_floor_y}")

run(field_pick 432 --game-arg scene=cf0210 --debug-action "@405 pick.at x=${_chest_x} y=${_chest_y}"
    --debug-action "@415 pick.at x=${_floor_x} y=${_floor_y}" --debug-action "@425 pick.at x=100 y=400")
pick_of(${_chest_x} ${_chest_y})
if(NOT _pick MATCHES "What: 3D scene" OR NOT _pick MATCHES "Layer: Scene"
   OR NOT _pick MATCHES "game: Character in slot ${_slot}, id [0-9a-f]+, the player")
    message(FATAL_ERROR "the player's chest did not pick the player:\n${_pick}")
endif()
pick_of(${_floor_x} ${_floor_y})
if(NOT _pick MATCHES "game: Field map [^\n]*, part ")
    message(FATAL_ERROR "the floor pixel did not pick a part of the field map:\n${_pick}")
endif()
string(REGEX MATCH "point ([-0-9.]+) ([-0-9.]+) ([-0-9.]+)" _found "${_pick}")
# The floor point lies at the player's height (a flat floor): within 0.25. Both are written with
# three decimals, compared in thousandths.
milli(${CMAKE_MATCH_2} _floor_milli)
milli(${_player_y} _player_milli)
math(EXPR _gap "${_floor_milli} - ${_player_milli}")
if(_gap GREATER 250 OR _gap LESS -250)
    message(FATAL_ERROR "the floor point's height ${CMAKE_MATCH_2} is not that of the player's floor (${_player_y})")
endif()
pick_of(100 400)
if(NOT _pick MATCHES "What: 2D interface" OR NOT _pick MATCHES "Layer: Interface")
    message(FATAL_ERROR "the message window pixel did not pick a 2D draw of the interface layer:\n${_pick}")
endif()
message("field: the player, the floor (${_gap} thousandths from the player's height) and the message window picked")

# ---- A battle ----
set(_battle --game-arg scene=cf0260 --debug-action "@ready x1.battle think=1 set=1")
run(battle_where 892 ${_battle} --debug-action "@885 x1.actor_pixel slot=9")
string(REGEX MATCH "actor 9 id ([0-9a-f]+) at [-0-9. ]+: feet at pixel [0-9]+ [0-9]+, chest at pixel ([0-9]+) ([0-9]+)" _found "${_log}")
if(NOT _found)
    message(FATAL_ERROR "the enemy's pixel was not written")
endif()
set(_enemy_x ${CMAKE_MATCH_2})
set(_enemy_y ${CMAKE_MATCH_3})
run(battle_pick 902 ${_battle} --debug-action "@885 pick.at x=${_enemy_x} y=${_enemy_y}"
    --debug-action "@895 pick.at x=27 y=44")
pick_of(${_enemy_x} ${_enemy_y})
if(NOT _pick MATCHES "game: Character in slot 9, id [0-9a-f]+, an enemy" OR NOT _pick MATCHES "game: Battle unit [0-9]+, enemy")
    message(FATAL_ERROR "the enemy's chest did not pick the enemy:\n${_pick}")
endif()
pick_of(27 44)
if(NOT _pick MATCHES "What: 2D interface" OR NOT _pick MATCHES "Layer: Interface")
    message(FATAL_ERROR "the party status pixel did not pick a 2D draw of the interface layer:\n${_pick}")
endif()
message("battle: the enemy and the party status picked")
