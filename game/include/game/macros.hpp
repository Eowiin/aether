#ifndef MACROS_HPP
#define MACROS_HPP

#include <numbers>

constexpr float FIXED_DT = 1.0f / 60.0f;
constexpr float PLAYER_ACCELERATION = 10.0f;
constexpr float PLAYER_DECELERATION = 5.0f;  // unités/s², résistance passive quand throttle = 0
constexpr float PLAYER_GRIP = 20.0f;  // unités/s², atténuation de la vitesse latérale
// Valeurs expérimentales pour le prototype arcade, pas une calibration réaliste
constexpr float PLAYER_WHEELBASE = 30.0f;  // unités, distance entre les essieux
constexpr float PLAYER_MAX_STEERING_ANGLE = 30.0f * std::numbers::pi_v<float> / 180.0f;  // rad (30°)
constexpr int MAX_TICKS_PER_FRAME = 5;

#endif
