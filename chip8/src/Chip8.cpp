#include "Chip8.h"
#include "Random.h"
#include <fstream>
#include <iostream>

void Chip8::LoadFont() {
  constexpr std::array<uint8_t, 80> font_set = {
      0xF0, 0x90, 0x90, 0x90, 0xF0, 0x20, 0x60, 0x20, 0x20, 0x70, 0xF0, 0x10,
      0xF0, 0x80, 0xF0, 0xF0, 0x10, 0xF0, 0x10, 0xF0, 0x90, 0x90, 0xF0, 0x10,
      0x10, 0xF0, 0x80, 0xF0, 0x10, 0xF0, 0xF0, 0x80, 0xF0, 0x90, 0xF0, 0xF0,
      0x10, 0x20, 0x40, 0x40, 0xF0, 0x90, 0xF0, 0x90, 0xF0, 0xF0, 0x90, 0xF0,
      0x10, 0xF0, 0xF0, 0x90, 0xF0, 0x90, 0x90, 0xE0, 0x90, 0xE0, 0x90, 0xE0,
      0xF0, 0x80, 0x80, 0x80, 0xF0, 0xE0, 0x90, 0x90, 0x90, 0xE0, 0xF0, 0x80,
      0xF0, 0x80, 0xF0, 0xF0, 0x80, 0xF0, 0x80, 0x80};
  std::copy(font_set.begin(), font_set.end(), memory.begin() + 0x050);
}

bool Chip8::LoadRom(const std::filesystem::path& rom) {
  if (!std::filesystem::exists(rom)) {
    return false;
  }
  std::uintmax_t size = std::filesystem::file_size(rom);
  if (size > memory.size() - 0x200) {
    return false;
  }

  std::ifstream file{rom, std::ios::binary};

  if (!file.is_open()) {
    return false;
  }
  file.read(reinterpret_cast<char*>(memory.data() + 0x200),
            static_cast<std::streamsize>(size));

  pc = 0x200;
  return true;
}

Chip8::Chip8() : pc{0}, I{0}, delay_timer{0}, sound_timer{0} {
  memory.fill(0);
  V.fill(0);
  display.reset();
  pressed_keys.reset();
  LoadFont();
}

void Chip8::DecrementTimers() {
  if (delay_timer > 0) {
    delay_timer = delay_timer - 1;
  }
  if (sound_timer > 0) {
    sound_timer = sound_timer - 1;
  }
}

void Chip8::KeyDown(uint8_t key) { pressed_keys.set(key); }
void Chip8::KeyUp(uint8_t key) {
  pressed_keys.set(key, false);
  if (key_waiting_register) {
    V[key_waiting_register.value()] = key;
    key_waiting_register = {};
  }
}

void Chip8::Cycle() {
  if (key_waiting_register) {
    return;
  }

  uint16_t instruction{
      static_cast<uint16_t>((memory[pc] << 8) | memory[pc + 1])};
  pc += 2;
  uint8_t X = (instruction & 0x0F00) >> 8;
  uint8_t Y = (instruction & 0x00F0) >> 4;
  uint8_t N = instruction & 0x000F;
  uint8_t NN = instruction & 0x00FF;
  uint16_t NNN = instruction & 0x0FFF;
  switch ((instruction & 0xF000) >> 12) {
    bool vF;
  case 0x0:
    if (N == 0x0)
      display.reset();
    if (N == 0xE) {
      pc = stack.top();
      stack.pop();
    }
    break;
  case 0x1:
    pc = NNN;
    break;
  case 0x2:
    stack.push(pc);
    pc = NNN;
    break;
  case 0x3:
    if (V[X] == NN)
      pc += 2;
    break;
  case 0x4:
    if (V[X] != NN)
      pc += 2;
    break;
  case 0x5:
    if (V[X] == V[Y])
      pc += 2;
    break;
  case 0x6:
    V[X] = NN;
    break;
  case 0x7:
    V[X] += NN;
    break;
  case 0x8:
    switch (N) {
    case 0x0:
      V[X] = V[Y];
      break;
    case 0x1:
      V[X] |= V[Y];
      break;
    case 0x2:
      V[X] &= V[Y];
      break;
    case 0x3:
      V[X] ^= V[Y];
      break;
    case 0x4:
      vF = V[Y] > std::numeric_limits<uint8_t>::max() - V[X];
      V[X] += V[Y];
      V[0xF] = vF;
      break;
    case 0x5:
      vF = V[Y] <= V[X];
      V[X] -= V[Y];
      V[0xF] = vF;
      break;
    case 0x6:
      // TODO: configurable quirk
      if (false) {
        V[X] = V[Y];
      }
      vF = V[X] & 0x1;
      V[X] >>= 1;
      V[0xF] = vF;
      break;
    case 0x7:
      vF = V[X] <= V[Y];
      V[X] = V[Y] - V[X];
      V[0xF] = vF;
      break;
    case 0xE:
      // TODO: configurable quirk
      if (false) {
        V[X] = V[Y];
      }
      vF = V[X] & 0x80;
      V[X] <<= 1;
      V[0xF] = vF;
      break;
    }
    break;
  case 0x9:
    if (V[X] != V[Y])
      pc += 2;
    break;
  case 0xA:
    I = NNN;
    break;
  case 0xB:
    // TODO: configurable quirk, NNN+V[0] or NN + V[X]
    pc = NNN + V[0];
    break;
  case 0xC:
    V[X] = Random::get<uint8_t>(0, std::numeric_limits<uint8_t>::max()) & NN;
    break;
  case 0xD: {
    uint8_t start_x = V[X] % CHIP8_WIDTH;
    uint8_t start_y = V[Y] % CHIP8_HEIGHT;
    V[0xF] = 0;

    for (uint8_t row = 0; row < N; ++row) {
      if (start_y + row >= CHIP8_HEIGHT)
        break;

      uint8_t sprite_data = memory[I + row];

      for (uint8_t col = 0; col < 8; ++col) {
        if (start_x + col >= CHIP8_WIDTH)
          break;

        uint8_t sprite_pixel = (sprite_data & (0x80 >> col));
        size_t display_index = (start_y + row) * CHIP8_WIDTH + (start_x + col);

        if (sprite_pixel != 0) {
          if (display.test(display_index)) {
            V[0xF] = 1;
          }

          display.flip(display_index);
        }
      }
    }
    break;
  }
  case 0xE: {
    auto to_match = V[X];
    if (NN == 0x9E && pressed_keys.test(to_match)) {
      pc += 2;
    } else if (NN == 0xA1 && !pressed_keys.test(to_match)) {
      pc += 2;
    }
    break;
  }
  case 0xF:
    switch (NN) {
    case 0x07:
      V[X] = delay_timer;
      break;
    case 0x15:
      delay_timer = V[X];
      break;
    case 0x18:
      sound_timer = V[X];
      break;
    case 0x0A:
      key_waiting_register = X;
      break;
    case 0x1E: {
      // Note: ambigious overflow behaviour
      vF = I <= 0x0FFF && V[X] > 0;
      I += V[X];
      V[0xF] = vF;
      break;
    }
    case 0x29:
      I = 0x050 + ((V[X] & 0xF) * 5);
      break;
    case 0x33: {
      uint8_t val = V[X];
      memory[I] = val / 100;
      memory[I + 1] = (val / 10) % 10;
      memory[I + 2] = val % 10;
      break;
    }
    case 0x55:
      // TODO: configurable I inc
      for (size_t offset{0}; offset <= X; ++offset) {
        memory[I + offset] = V[offset];
      }
      break;
    case 0x65:
      // TODO: configurable I inc
      for (size_t offset{0}; offset <= X; ++offset) {
        V[offset] = memory[I + offset];
      }
    }
    break;
  }
}
