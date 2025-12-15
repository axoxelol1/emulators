#include "Chip8.h"
#include "SDL3/SDL_audio.h"
#include "SDL3/SDL_events.h"
#include "SDL3/SDL_video.h"
#include <SDL3/SDL.h>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <optional>

static SDL_Window* window = NULL;
static SDL_Renderer* renderer = NULL;
static SDL_AudioStream* stream = NULL;

constexpr int PIXEL_SCALE = 10;
static uint8_t fade_buffer[CHIP8_WIDTH * CHIP8_HEIGHT] = {0};

constexpr uint8_t MAX_FADE_LEVEL = 10;

constexpr std::optional<uint8_t> scancode_to_val(const SDL_Scancode scancode) {
  switch (scancode) {
  case SDL_SCANCODE_1:
    return 0x1;
  case SDL_SCANCODE_2:
    return 0x2;
  case SDL_SCANCODE_3:
    return 0x3;
  case SDL_SCANCODE_4:
    return 0xC;
  case SDL_SCANCODE_Q:
    return 0x4;
  case SDL_SCANCODE_W:
    return 0x5;
  case SDL_SCANCODE_E:
    return 0x6;
  case SDL_SCANCODE_R:
    return 0xD;
  case SDL_SCANCODE_A:
    return 0x7;
  case SDL_SCANCODE_S:
    return 0x8;
  case SDL_SCANCODE_D:
    return 0x9;
  case SDL_SCANCODE_F:
    return 0xE;
  case SDL_SCANCODE_Z:
    return 0xA;
  case SDL_SCANCODE_X:
    return 0x0;
  case SDL_SCANCODE_C:
    return 0xB;
  case SDL_SCANCODE_V:
    return 0xF;
  default:
    return {};
  }
}

void play_audio() {
  static unsigned long current_sine_sample{0};
  constexpr float SAMPLE_RATE = 8000.0f;
  constexpr float TONE_FREQ = 440.0f;

  constexpr int NUM_SAMPLES = 512;
  constexpr int minimum_audio = (NUM_SAMPLES * sizeof(float)) / 2;

  if (SDL_GetAudioStreamQueued(stream) < minimum_audio) {
    static float samples[NUM_SAMPLES];

    for (unsigned long i = 0; i < NUM_SAMPLES; i++) {
      float time = (float)(current_sine_sample + i) / SAMPLE_RATE;
      float phase = fmod(time * TONE_FREQ, 1.0f);

      if (phase < 0.5f) {
        samples[i] = 0.5f;
      } else {
        samples[i] = -0.5f;
      }
    }

    current_sine_sample += NUM_SAMPLES;

    SDL_PutAudioStreamData(stream, samples, sizeof(samples));
  }
}

void draw_display(const Chip8& chip8, SDL_Renderer* renderer) {
  SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
  SDL_RenderClear(renderer);

  for (size_t y{0}; y < CHIP8_HEIGHT; ++y) {
    for (size_t x{0}; x < CHIP8_WIDTH; ++x) {
      size_t index = x + y * CHIP8_WIDTH;
      bool pixel_is_on = chip8.GetDisplay().test(index);

      if (pixel_is_on) {
        fade_buffer[index] = MAX_FADE_LEVEL;
      } else {
        if (fade_buffer[index] > 0) {
          --fade_buffer[index];
        }
      }

      if (fade_buffer[index] > 0) {
        uint8_t intensity =
            static_cast<uint8_t>(255 * fade_buffer[index] / MAX_FADE_LEVEL);

        SDL_SetRenderDrawColor(renderer, intensity, intensity, intensity, 255);

        SDL_FRect dest_rect = {(float)(x * PIXEL_SCALE),
                               (float)(y * PIXEL_SCALE), (float)PIXEL_SCALE,
                               (float)PIXEL_SCALE};

        SDL_RenderFillRect(renderer, &dest_rect);
      }
    }
  }

  SDL_RenderPresent(renderer);
}

int main(int argc, char** argv) {
  if (argc < 2) {
    std::cout << "Give a rom to load";
    return 0;
  }
  auto file = argv[1];
  Chip8 c8{};
  if (!c8.LoadRom(file)) {
    std::cout << "Failed to load rom";
    return 0;
  };

  SDL_AudioSpec spec;

  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
    SDL_Log("Couldn't initialize SDL: %s", SDL_GetError());
    return 1;
  }

  if (!SDL_CreateWindowAndRenderer("CHIP-8", CHIP8_WIDTH * PIXEL_SCALE,
                                   CHIP8_HEIGHT * PIXEL_SCALE, 0, &window,
                                   &renderer)) {
    SDL_Log("Couldn't create window/renderer: %s", SDL_GetError());
    return 1;
  }

  spec.channels = 1;
  spec.format = SDL_AUDIO_F32;
  spec.freq = 8000;
  stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                     NULL, NULL);
  if (!stream) {
    SDL_Log("Couldn't create audio stream: %s", SDL_GetError());
    return SDL_APP_FAILURE;
  }

  SDL_ResumeAudioStreamDevice(stream);

  const auto timer_cycle_duration = std::chrono::microseconds(1000000 / 60);
  const auto cpu_cycle_duration = std::chrono::microseconds(1000000 / 700);
  auto last_frame_tick = std::chrono::high_resolution_clock::now();
  auto last_cpu_tick = std::chrono::high_resolution_clock::now();

  bool done = false;
  while (!done) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_EVENT_QUIT) {
        done = true;
      } else if (event.type == SDL_EVENT_KEY_DOWN) {
        auto key = scancode_to_val(event.key.scancode);
        if (key)
          c8.KeyDown(key.value());
      } else if (event.type == SDL_EVENT_KEY_UP) {
        auto key = scancode_to_val(event.key.scancode);
        if (key)
          c8.KeyUp(key.value());
      }
    }

    auto now = std::chrono::high_resolution_clock::now();
    auto elapsed_cpu = now - last_cpu_tick;
    if (elapsed_cpu >= cpu_cycle_duration) {
      last_cpu_tick = now;
      c8.Cycle();
    }

    now = std::chrono::high_resolution_clock::now();
    auto elapsed_frame = now - last_frame_tick;
    if (elapsed_frame >= timer_cycle_duration) {
      last_frame_tick = now;
      draw_display(c8, renderer);
      c8.DecrementTimers();
    }
    if (c8.SoundPlaying()) {
      play_audio();
    }
    // TODO: handle case where ticks are skipped
  }

  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
