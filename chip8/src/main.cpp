#include "Random.h"
#include "SDL3/SDL_audio.h"
#include "SDL3/SDL_events.h"
#include "SDL3/SDL_video.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <bitset>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <optional>
#include <stack>

static SDL_Window* window = NULL;
static SDL_Renderer* renderer = NULL;
static SDL_AudioStream* stream = NULL;

constexpr size_t CHIP8_WIDTH = 64;
constexpr size_t CHIP8_HEIGHT = 32;

constexpr int PIXEL_SCALE = 10;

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

constexpr std::optional<SDL_Scancode> val_to_scancode(const uint8_t val) {
  switch (val) {
  case 0x1:
    return SDL_SCANCODE_1;
  case 0x2:
    return SDL_SCANCODE_2;
  case 0x3:
    return SDL_SCANCODE_3;
  case 0xC:
    return SDL_SCANCODE_4;
  case 0x4:
    return SDL_SCANCODE_Q;
  case 0x5:
    return SDL_SCANCODE_W;
  case 0x6:
    return SDL_SCANCODE_E;
  case 0xD:
    return SDL_SCANCODE_R;
  case 0x7:
    return SDL_SCANCODE_A;
  case 0x8:
    return SDL_SCANCODE_S;
  case 0x9:
    return SDL_SCANCODE_D;
  case 0xE:
    return SDL_SCANCODE_F;
  case 0xA:
    return SDL_SCANCODE_Z;
  case 0x0:
    return SDL_SCANCODE_X;
  case 0xB:
    return SDL_SCANCODE_C;
  case 0xF:
    return SDL_SCANCODE_V;
  default:
    return {};
  }
}

constexpr std::array<uint8_t, 80> font_set = {
    0xF0, 0x90, 0x90, 0x90, 0xF0, 0x20, 0x60, 0x20, 0x20, 0x70, 0xF0, 0x10,
    0xF0, 0x80, 0xF0, 0xF0, 0x10, 0xF0, 0x10, 0xF0, 0x90, 0x90, 0xF0, 0x10,
    0x10, 0xF0, 0x80, 0xF0, 0x10, 0xF0, 0xF0, 0x80, 0xF0, 0x90, 0xF0, 0xF0,
    0x10, 0x20, 0x40, 0x40, 0xF0, 0x90, 0xF0, 0x90, 0xF0, 0xF0, 0x90, 0xF0,
    0x10, 0xF0, 0xF0, 0x90, 0xF0, 0x90, 0x90, 0xE0, 0x90, 0xE0, 0x90, 0xE0,
    0xF0, 0x80, 0x80, 0x80, 0xF0, 0xE0, 0x90, 0x90, 0x90, 0xE0, 0xF0, 0x80,
    0xF0, 0x80, 0xF0, 0xF0, 0x80, 0xF0, 0x80, 0x80};

struct Chip8 {
  Chip8() {
    std::copy(font_set.begin(), font_set.end(), memory.begin() + 0x050);
  }
  uint16_t fetch_and_inc() {
    uint16_t instruction{
        static_cast<uint16_t>((memory[pc] << 8) | memory[pc + 1])};
    pc += 2;
    return instruction;
  }
  std::array<uint8_t, 4096> memory{};
  std::bitset<CHIP8_HEIGHT * CHIP8_WIDTH> display{};
  uint16_t pc{};
  uint16_t I{};
  std::stack<uint16_t> stack{};
  uint8_t delay_timer{0};
  uint8_t sound_timer{0};
  std::array<uint8_t, 16> registers{};
};

bool load_rom(Chip8& chip8, const std::string& rom_path) {
  if (!std::filesystem::exists(rom_path)) {
    SDL_Log("Cannot find rom: %s", rom_path.c_str());
    return false;
  }
  std::uintmax_t size = std::filesystem::file_size(rom_path);
  if (size > chip8.memory.size() - 0x200) {
    SDL_Log("ROM file size (%zu bytes) is too large.", (size_t)size);
    return false;
  }

  std::ifstream file{rom_path, std::ios::binary};

  if (!file.is_open()) {
    SDL_Log("Failed to open ROM file: %s", rom_path.c_str());
    return false;
  }

  file.read(reinterpret_cast<char*>(chip8.memory.data() + 0x200),
            static_cast<std::streamsize>(size));

  file.close();

  chip8.pc = 0x200;

  SDL_Log("Successfully loaded ROM: %s. Size: %zu bytes.", rom_path.c_str(),
          (size_t)size);
  return true;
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

  SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);

  for (size_t y{0}; y < CHIP8_HEIGHT; ++y) {
    for (size_t x{0}; x < CHIP8_WIDTH; ++x) {
      size_t index = x + y * CHIP8_WIDTH;

      if (chip8.display.test(index)) {
        SDL_FRect dest_rect = {
            (float)(x * PIXEL_SCALE), // x position (scaled)
            (float)(y * PIXEL_SCALE), // y position (scaled)
            (float)PIXEL_SCALE,       // width
            (float)PIXEL_SCALE        // height
        };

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
  if (!load_rom(c8, file)) {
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
  auto last_timer_tick = std::chrono::high_resolution_clock::now();
  auto last_cpu_tick = std::chrono::high_resolution_clock::now();

  bool done = false;
  while (!done) {
    SDL_Event event;
    bool need_draw{false};

    std::optional<uint8_t> key{};
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_EVENT_QUIT) {
        done = true;
      } else if (event.type == SDL_EVENT_KEY_DOWN) {
        key = scancode_to_val(event.key.scancode);
      }
    }

    // CPU TICK
    auto now = std::chrono::high_resolution_clock::now();
    auto elapsed_cpu = now - last_cpu_tick;
    if (elapsed_cpu >= cpu_cycle_duration) {
      last_cpu_tick = now;
      uint16_t instruction = c8.fetch_and_inc();
      uint8_t X = (instruction & 0x0F00) >> 8;
      uint8_t Y = (instruction & 0x00F0) >> 4;
      uint8_t N = instruction & 0x000F;
      uint8_t NN = instruction & 0x00FF;
      uint16_t NNN = instruction & 0x0FFF;
      switch ((instruction & 0xF000) >> 12) {
        bool vF;
      case 0x0:
        if (N == 0x0)
          c8.display.reset();
        if (N == 0xE) {
          c8.pc = c8.stack.top();
          c8.stack.pop();
        }
        break;
      case 0x1:
        c8.pc = NNN;
        break;
      case 0x2:
        c8.stack.push(c8.pc);
        c8.pc = NNN;
        break;
      case 0x3:
        if (c8.registers[X] == NN)
          c8.pc += 2;
        break;
      case 0x4:
        if (c8.registers[X] != NN)
          c8.pc += 2;
        break;
      case 0x5:
        if (c8.registers[X] == c8.registers[Y])
          c8.pc += 2;
        break;
      case 0x6:
        c8.registers[X] = NN;
        break;
      case 0x7:
        c8.registers[X] += NN;
        break;
      case 0x8:
        switch (N) {
        case 0x0:
          c8.registers[X] = c8.registers[Y];
          break;
        case 0x1:
          c8.registers[X] |= c8.registers[Y];
          break;
        case 0x2:
          c8.registers[X] &= c8.registers[Y];
          break;
        case 0x3:
          c8.registers[X] ^= c8.registers[Y];
          break;
        case 0x4:
          vF = c8.registers[Y] >
               std::numeric_limits<uint8_t>::max() - c8.registers[X];
          c8.registers[X] += c8.registers[Y];
          c8.registers[0xF] = vF;
          break;
        case 0x5:
          vF = c8.registers[Y] <= c8.registers[X];
          c8.registers[X] -= c8.registers[Y];
          c8.registers[0xF] = vF;
          break;
        case 0x6:
          // FIXME: configurable
          if (false) {
            c8.registers[X] = c8.registers[Y];
          }
          vF = c8.registers[X] & 0x1;
          c8.registers[X] >>= 1;
          c8.registers[0xF] = vF;
          break;
        case 0x7:
          vF = c8.registers[X] <= c8.registers[Y];
          c8.registers[X] = c8.registers[Y] - c8.registers[X];
          c8.registers[0xF] = vF;
          break;
        case 0xE:
          // FIXME: configurable
          if (false) {
            c8.registers[X] = c8.registers[Y];
          }
          vF = c8.registers[X] & 0x80;
          c8.registers[X] <<= 1;
          c8.registers[0xF] = vF;
          break;
        }
        break;
      case 0x9:
        if (c8.registers[X] != c8.registers[Y])
          c8.pc += 2;
        break;
      case 0xA:
        c8.I = NNN;
        break;
      case 0xB:
        // FIXME: configurable
        c8.pc = NNN + c8.registers[0];
        break;
      case 0xC:
        c8.registers[X] =
            Random::get<uint8_t>(0, std::numeric_limits<uint8_t>::max()) & NN;
        break;
      case 0xD: {
        need_draw = true;
        uint8_t start_x = c8.registers[X] % CHIP8_WIDTH;
        uint8_t start_y = c8.registers[Y] % CHIP8_HEIGHT;
        c8.registers[0xF] = 0;

        for (uint8_t row = 0; row < N; ++row) {
          if (start_y + row >= CHIP8_HEIGHT)
            break;

          uint8_t sprite_data = c8.memory[c8.I + row];

          for (uint8_t col = 0; col < 8; ++col) {
            if (start_x + col >= CHIP8_WIDTH)
              break;

            uint8_t sprite_pixel = (sprite_data & (0x80 >> col));
            size_t display_index =
                (start_y + row) * CHIP8_WIDTH + (start_x + col);

            if (sprite_pixel != 0) {
              if (c8.display.test(display_index)) {
                c8.registers[0xF] = 1;
              }

              c8.display.flip(display_index);
            }
          }
        }
        break;
      }
      case 0xE: {
        const bool* pressed_keys = SDL_GetKeyboardState(nullptr);
        const std::optional<SDL_Scancode> to_match =
            val_to_scancode(c8.registers[X]);
        if (!to_match)
          break;
        if (NN == 0x9E && pressed_keys[to_match.value()]) {
          c8.pc += 2;
        } else if (NN == 0xA1 && !pressed_keys[to_match.value()]) {
          c8.pc += 2;
        }
        break;
      }
      case 0xF:
        switch (NN) {
        case 0x07:
          c8.registers[X] = c8.delay_timer;
          break;
        case 0x15:
          c8.delay_timer = c8.registers[X];
          break;
        case 0x18:
          c8.sound_timer = c8.registers[X];
          break;
        case 0x0A:
          if (key.has_value()) {
            c8.memory[X] = key.value();
          } else {
            c8.pc -= 2;
          }
          break;
        case 0x1E: {
          // Note: ambigious overflow behaviour
          vF = c8.I <= 0x0FFF && c8.registers[X] > 0;
          c8.I += c8.registers[X];
          c8.registers[0xF] = vF;
          break;
        }
        case 0x29:
          c8.I = 0x050 + ((c8.registers[X] & 0xF) * 5);
          break;
        case 0x33: {
          uint8_t val = c8.registers[X];
          c8.memory[c8.I] = val / 100;
          c8.memory[c8.I + 1] = (val / 10) % 10;
          c8.memory[c8.I + 2] = val % 10;
          break;
        }
        case 0x55:
          // FIXME: configurable I inc
          for (size_t offset{0}; offset <= X; ++offset) {
            c8.memory[c8.I + offset] = c8.registers[offset];
          }
          break;
        case 0x65:
          // FIXME: configurable I inc
          for (size_t offset{0}; offset <= X; ++offset) {
            c8.registers[offset] = c8.memory[c8.I + offset];
          }
        }
        break;
      }
    }

    now = std::chrono::high_resolution_clock::now();
    auto elapsed_timer = now - last_timer_tick;

    if (elapsed_timer >= timer_cycle_duration) {
      last_timer_tick = now;
      if (c8.delay_timer > 0) {
        c8.delay_timer--;
      }

      if (c8.sound_timer > 0) {
        c8.sound_timer--;
      }
    }
    if (c8.sound_timer > 0) {
      play_audio();
    }
    if (need_draw)
      draw_display(c8, renderer);
    // TODO: hanlde case where ticks are skipped
  }

  SDL_DestroyWindow(window);

  SDL_Quit();
  return 0;
}
