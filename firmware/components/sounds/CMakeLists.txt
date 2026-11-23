idf_component_register(SRCS "src/sounds.cpp"
                       INCLUDE_DIRS include
                       REQUIRES logic
                       EMBED_FILES pcm/horn.pcm pcm/engine_start.pcm pcm/engine_idle.pcm
                                   pcm/engine_drive.pcm pcm/siren.pcm pcm/beeper.pcm pcm/sleepy.pcm)
