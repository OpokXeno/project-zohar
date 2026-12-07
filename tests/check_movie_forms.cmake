# The editable form of a movie played in its place, in hidden step runs with the sound written to
# a file: the mods that test_movie_forms writes (each game's export of a movie, and a movie of
# 1920 x 1080 pictures at 60 a second) against the game's own movie through the sound probe of each
# game (sound=movie,NAME). The export gives the picture of the game's movie at the same frame, a
# sound that zaudcmp passes against the game's, and the same end; the movie at 60 a second ends
# after its 3 seconds. Needs -DPROGRAM=<zohar> -DAUDCMP=<zaudcmp> -DX1=<folder> -DX2=<folder>
# [-DX3=<folder>] -DOUT=<folder>. Prints "skipped" and stops without the packs or the mods.
set(_mods "${OUT}/movie_forms")
set(_cases "")
if(DEFINED X1 AND EXISTS "${X1}/main.zpk" AND EXISTS "${_mods}/x1_mod/mod.toml")
    list(APPEND _cases "x1|data/movie/mpeg2/1004_1.pss|movie,1004_1|300|100|140|91")
endif()
if(DEFINED X2 AND EXISTS "${X2}/main.zpk" AND EXISTS "${_mods}/x2_mod/mod.toml")
    list(APPEND _cases "x2|movie/s020100.sfd|movie,s020100|600|200|362|182")
endif()
if(DEFINED X3 AND EXISTS "${X3}/main.zpk" AND EXISTS "${_mods}/x3_mod/mod.toml")
    list(APPEND _cases "x3|mov/titlebg1.sfd|movie,titlebg1|2600|200|0|0")
endif()
if(NOT _cases)
    message("skipped: the packs and the mods of test_movie_forms are needed")
    return()
endif()
set(ENV{SDL_AUDIODRIVER} dummy)

# run(NAME GAME FRAMES args...): one hidden step run; its log in _log, its state-hash line in _hash.
function(run name game frames)
    set(_data "${OUT}/movie_forms_${name}")
    file(REMOVE_RECURSE "${_data}")
    file(MAKE_DIRECTORY "${_data}")
    if(game STREQUAL "x1")
        set(_pack "${X1}/main.zpk")
    elseif(game STREQUAL "x2")
        set(_pack "${X2}/main.zpk")
    else()
        set(_pack "${X3}/main.zpk")
    endif()
    execute_process(COMMAND "${PROGRAM}" --game ${game} --pack "${_pack}" --data-dir "${_data}" --hidden --step
                            --no-input --frames ${frames} --state-hash --audio-out "${_data}/audio.wav" ${ARGN}
                    OUTPUT_VARIABLE _out ERROR_VARIABLE _out RESULT_VARIABLE _result TIMEOUT 600)
    file(WRITE "${_data}/log.txt" "${_out}")
    if(NOT _result EQUAL 0)
        message(FATAL_ERROR "the run ${name} ended with ${_result}; log in ${_data}/log.txt")
    endif()
    string(REGEX MATCH "state-hash [^\n]*picture=[0-9a-f]+" _line "${_out}")
    set(_log "${_out}" PARENT_SCOPE)
    set(_hash "${_line}" PARENT_SCOPE)
endfunction()

# ended(FRAMES WHAT): the probe's movie ended after FRAMES frames (when FRAMES > 0), or extracts
# the actual frame count into _ended_frames when FRAMES == 0.
function(ended frames what)
    string(REGEX MATCH "ended after ([0-9]+) frames" _got "${_log}")
    if(NOT _got)
        message(FATAL_ERROR "${what}: expected the movie to end, got no end line")
    endif()
    set(_actual "${CMAKE_MATCH_1}")
    if(frames GREATER 0 AND NOT _actual EQUAL frames)
        message(FATAL_ERROR "${what}: expected the movie to end after ${frames} frames, got '${_got}'")
    endif()
    set(_ended_frames "${_actual}" PARENT_SCOPE)
endfunction()

function(same_sound name reference port)
    execute_process(COMMAND "${AUDCMP}" "${OUT}/movie_forms_${reference}/audio.wav" "${OUT}/movie_forms_${port}/audio.wav"
                            --item ${name} RESULT_VARIABLE _result OUTPUT_VARIABLE _report ERROR_VARIABLE _report)
    message("${_report}")
    if(NOT _result EQUAL 0)
        message(FATAL_ERROR "${name}: the sound of the form differs from the movie's")
    endif()
endfunction()

foreach(_spec IN LISTS _cases)
    string(REPLACE "|" ";" _case "${_spec}")
    list(GET _case 0 _game)
    list(GET _case 2 _probe)
    list(GET _case 3 _frames)
    list(GET _case 4 _middle)
    list(GET _case 5 _end)
    list(GET _case 6 _end60)
    # The picture in the middle of the movie, from the game's movie and from its form.
    run(${_game}_middle ${_game} ${_middle} --game-arg sound=${_probe})
    set(_original "${_hash}")
    run(${_game}_middle_form ${_game} ${_middle} --game-arg sound=${_probe} --mod "${_mods}/${_game}_mod")
    if(NOT _log MATCHES "mod movie-${_game} 1 mounted")
        message(FATAL_ERROR "${_game}: the mod of the form was not mounted")
    endif()
    if(NOT _hash STREQUAL _original)
        message(FATAL_ERROR "${_game}: the form shows another picture at frame ${_middle}: '${_hash}' against '${_original}'")
    endif()
    # The whole movie: the same end and the same sound.
    run(${_game}_whole ${_game} ${_frames} --game-arg sound=${_probe})
    ended(${_end} "${_game}, the game's movie")
    set(_expected_end "${_ended_frames}")
    run(${_game}_whole_form ${_game} ${_frames} --game-arg sound=${_probe} --mod "${_mods}/${_game}_mod")
    ended(${_expected_end} "${_game}, the form")
    same_sound(${_game}_movie_form ${_game}_whole ${_game}_whole_form)
    # 1920 x 1080 at 60 pictures a second for 3 seconds: it ends with its last picture's time.
    run(${_game}_60 ${_game} ${_frames} --game-arg sound=${_probe} --mod "${_mods}/${_game}_mod60")
    ended(${_end60} "${_game}, the movie at 60 pictures a second")
    if(_end60 EQUAL 0 AND (_ended_frames LESS 178 OR _ended_frames GREATER 185))
        message(FATAL_ERROR "${_game}, the movie at 60 pictures a second: expected about 180 frames, got ${_ended_frames}")
    endif()
endforeach()
message("the forms of the games play as their movies")
