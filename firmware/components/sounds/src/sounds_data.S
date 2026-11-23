/* Embedded PCM (s16le mono 22050 Hz). Each blob is 4-byte aligned. */

    .section .rodata.sounds,"a"
    .balign 4
    .global _binary_horn_pcm_start
    .global _binary_horn_pcm_end
_binary_horn_pcm_start:
    .incbin "horn.pcm"
_binary_horn_pcm_end:

    .section .rodata.sounds,"a"
    .balign 4
    .global _binary_engine_start_pcm_start
    .global _binary_engine_start_pcm_end
_binary_engine_start_pcm_start:
    .incbin "engine_start.pcm"
_binary_engine_start_pcm_end:

    .section .rodata.sounds,"a"
    .balign 4
    .global _binary_engine_idle_pcm_start
    .global _binary_engine_idle_pcm_end
_binary_engine_idle_pcm_start:
    .incbin "engine_idle.pcm"
_binary_engine_idle_pcm_end:

    .section .rodata.sounds,"a"
    .balign 4
    .global _binary_engine_drive_pcm_start
    .global _binary_engine_drive_pcm_end
_binary_engine_drive_pcm_start:
    .incbin "engine_drive.pcm"
_binary_engine_drive_pcm_end:

    .section .rodata.sounds,"a"
    .balign 4
    .global _binary_siren_pcm_start
    .global _binary_siren_pcm_end
_binary_siren_pcm_start:
    .incbin "siren.pcm"
_binary_siren_pcm_end:

    .section .rodata.sounds,"a"
    .balign 4
    .global _binary_beeper_pcm_start
    .global _binary_beeper_pcm_end
_binary_beeper_pcm_start:
    .incbin "beeper.pcm"
_binary_beeper_pcm_end:

    .section .rodata.sounds,"a"
    .balign 4
    .global _binary_sleepy_pcm_start
    .global _binary_sleepy_pcm_end
_binary_sleepy_pcm_start:
    .incbin "sleepy.pcm"
_binary_sleepy_pcm_end:
