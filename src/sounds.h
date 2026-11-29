#pragma once
#include "raylib.h"
#include <math.h>
#include <stdlib.h>

// Procedural sound generator for Kids Physics Game
// Generates audio waveforms entirely in memory so no external asset files are needed!

typedef struct {
    Sound chime;
    Sound bounce;
    Sound thud;
    Sound pop;
    Sound bumper;
    Sound portal;
    Sound click;
} GameSounds;

static GameSounds g_sounds = {0};

static Sound GenerateSineSound(float frequency, float duration, float decayRate, float volume) {
    int sampleRate = 44100;
    int sampleCount = (int)(sampleRate * duration);
    short *data = (short *)malloc(sampleCount * sizeof(short));
    if (!data) return (Sound){0};

    float freqRadians = 2.0f * 3.1415926535f * frequency / (float)sampleRate;
    for (int i = 0; i < sampleCount; i++) {
        float t = (float)i / (float)sampleCount;
        float envelope = expf(-decayRate * t);
        float sample = sinf(freqRadians * (float)i) * envelope * volume;
        if (sample > 1.0f) sample = 1.0f;
        if (sample < -1.0f) sample = -1.0f;
        data[i] = (short)(sample * 32767.0f);
    }

    Wave wave = {
        .frameCount = sampleCount,
        .sampleRate = sampleRate,
        .sampleSize = 16,
        .channels = 1,
        .data = data
    };

    Sound sound = LoadSoundFromWave(wave);
    UnloadWave(wave);
    return sound;
}

static Sound GenerateChimeSound(float freq1, float freq2, float duration) {
    int sampleRate = 44100;
    int sampleCount = (int)(sampleRate * duration);
    short *data = (short *)malloc(sampleCount * sizeof(short));
    if (!data) return (Sound){0};

    float w1 = 2.0f * 3.1415926535f * freq1 / (float)sampleRate;
    float w2 = 2.0f * 3.1415926535f * freq2 / (float)sampleRate;

    for (int i = 0; i < sampleCount; i++) {
        float t = (float)i / (float)sampleCount;
        float env = expf(-5.0f * t);
        float s1 = sinf(w1 * (float)i) * 0.6f;
        float s2 = sinf(w2 * (float)i) * 0.4f;
        float sample = (s1 + s2) * env * 0.8f;
        data[i] = (short)(sample * 32767.0f);
    }

    Wave wave = {
        .frameCount = sampleCount,
        .sampleRate = sampleRate,
        .sampleSize = 16,
        .channels = 1,
        .data = data
    };

    Sound sound = LoadSoundFromWave(wave);
    UnloadWave(wave);
    return sound;
}

static Sound GeneratePopSound(void) {
    int sampleRate = 44100;
    float duration = 0.12f;
    int sampleCount = (int)(sampleRate * duration);
    short *data = (short *)malloc(sampleCount * sizeof(short));
    if (!data) return (Sound){0};

    for (int i = 0; i < sampleCount; i++) {
        float t = (float)i / (float)sampleCount;
        // Pitch sweeps rapidly from 350Hz up to 900Hz then decays
        float freq = 350.0f + 650.0f * t;
        float w = 2.0f * 3.1415926535f * freq / (float)sampleRate;
        float env = (1.0f - t) * (1.0f - t);
        float sample = sinf(w * (float)i) * env * 0.7f;
        data[i] = (short)(sample * 32767.0f);
    }

    Wave wave = {
        .frameCount = sampleCount,
        .sampleRate = sampleRate,
        .sampleSize = 16,
        .channels = 1,
        .data = data
    };

    Sound sound = LoadSoundFromWave(wave);
    UnloadWave(wave);
    return sound;
}

static Sound GenerateWhooshPortalSound(void) {
    int sampleRate = 44100;
    float duration = 0.25f;
    int sampleCount = (int)(sampleRate * duration);
    short *data = (short *)malloc(sampleCount * sizeof(short));
    if (!data) return (Sound){0};

    float phase = 0.0f;
    for (int i = 0; i < sampleCount; i++) {
        float t = (float)i / (float)sampleCount;
        // Modulated swirling frequency
        float freq = 200.0f + 400.0f * sinf(t * 3.1415926535f);
        phase += 2.0f * 3.1415926535f * freq / (float)sampleRate;
        float env = sinf(t * 3.1415926535f);
        float sample = sinf(phase) * env * 0.6f;
        data[i] = (short)(sample * 32767.0f);
    }

    Wave wave = {
        .frameCount = sampleCount,
        .sampleRate = sampleRate,
        .sampleSize = 16,
        .channels = 1,
        .data = data
    };

    Sound sound = LoadSoundFromWave(wave);
    UnloadWave(wave);
    return sound;
}

static void InitGameSounds(void) {
    InitAudioDevice();
    SetMasterVolume(0.85f);

    g_sounds.bounce = GenerateSineSound(320.0f, 0.10f, 15.0f, 0.6f);
    g_sounds.thud   = GenerateSineSound(80.0f,  0.22f, 10.0f, 0.8f);
    g_sounds.chime  = GenerateChimeSound(660.0f, 1320.0f, 0.45f);
    g_sounds.bumper = GenerateChimeSound(880.0f, 1760.0f, 0.35f);
    g_sounds.pop    = GeneratePopSound();
    g_sounds.portal = GenerateWhooshPortalSound();
    g_sounds.click  = GenerateSineSound(1200.0f, 0.04f, 25.0f, 0.4f);
}

static void CloseGameSounds(void) {
    UnloadSound(g_sounds.bounce);
    UnloadSound(g_sounds.thud);
    UnloadSound(g_sounds.chime);
    UnloadSound(g_sounds.bumper);
    UnloadSound(g_sounds.pop);
    UnloadSound(g_sounds.portal);
    UnloadSound(g_sounds.click);
    CloseAudioDevice();
}
