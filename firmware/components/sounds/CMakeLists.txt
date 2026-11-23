# PCM blobs are pulled in by sounds_data.S with .incbin (EMBED_FILES emits no
# alignment directive, so blob alignment would depend on link layout).
set(SOUND_NAMES horn engine_start engine_idle engine_drive siren beeper sleepy)
set(SOUND_PCM_FILES "")
foreach(n ${SOUND_NAMES})
  list(APPEND SOUND_PCM_FILES ${CMAKE_CURRENT_LIST_DIR}/pcm/${n}.pcm)
endforeach()

idf_component_register(SRCS "src/sounds.cpp" "src/sounds_data.S"
                       INCLUDE_DIRS include
                       REQUIRES logic)

# .incbin is resolved by the assembler, which needs its own -I (gcc's -I only reaches cpp).
# Rebuild when a .pcm changes.
target_compile_options(${COMPONENT_LIB} PRIVATE -Wa,-I${CMAKE_CURRENT_LIST_DIR}/pcm)
set_source_files_properties(src/sounds_data.S PROPERTIES OBJECT_DEPENDS "${SOUND_PCM_FILES}")
