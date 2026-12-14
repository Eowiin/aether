#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cmath>
#include <numbers>
#include "game/components/player_input.hpp"
#include "game/components/position.hpp"
#include "game/components/rotation.hpp"
#include "game/components/velocity.hpp"
#include "game/macros.hpp"
#include "game/player_control_system.hpp"
#include "game/velocity_decomposition.hpp"
#include "ecs/registry.hpp"

using Catch::Matchers::WithinAbs;

namespace {
constexpr float PI = std::numbers::pi_v<float>;
constexpr float EPS = 1e-4f;
// Variation de vitesse produite par un tick à plein régime
constexpr float DV = PLAYER_ACCELERATION * FIXED_DT;

entity_t make_car(Registry& registry, float angle, PlayerInput input) {
    auto e = registry.create();
    registry.emplace<Velocity>(e, Vec2{0.0f, 0.0f});
    registry.emplace<Rotation>(e, angle);
    registry.emplace<PlayerInput>(e, input);
    return e;
}
}  // namespace

TEST_CASE("PlayerControlSystem - Z avance dans la direction du véhicule") {
    Registry registry;

    // throttle = 1, steering = 0 : l'angle ne bouge pas
    auto right = make_car(registry, 0.0f, PlayerInput{1.0f, 0.0f});
    auto down = make_car(registry, PI / 2.0f, PlayerInput{1.0f, 0.0f});
    auto left = make_car(registry, PI, PlayerInput{1.0f, 0.0f});
    auto up = make_car(registry, 3.0f * PI / 2.0f, PlayerInput{1.0f, 0.0f});

    player_control_system(registry, FIXED_DT);

    const Vec2 vr = registry.get<Velocity>(right).value;
    CHECK_THAT(vr.x, WithinAbs(DV, EPS));
    CHECK_THAT(vr.y, WithinAbs(0.0f, EPS));

    const Vec2 vd = registry.get<Velocity>(down).value;
    CHECK_THAT(vd.x, WithinAbs(0.0f, EPS));
    CHECK_THAT(vd.y, WithinAbs(DV, EPS));

    const Vec2 vl = registry.get<Velocity>(left).value;
    CHECK_THAT(vl.x, WithinAbs(-DV, EPS));
    CHECK_THAT(vl.y, WithinAbs(0.0f, EPS));

    const Vec2 vu = registry.get<Velocity>(up).value;
    CHECK_THAT(vu.x, WithinAbs(0.0f, EPS));
    CHECK_THAT(vu.y, WithinAbs(-DV, EPS));
}

TEST_CASE("PlayerControlSystem - l'accélération s'ajoute à la vitesse existante") {
    Registry registry;
    // Voiture tournée vers le bas (90°), qui glisse déjà vers la droite
    auto a = make_car(registry, PI / 2.0f, PlayerInput{1.0f, 0.0f});
    registry.get<Velocity>(a).value = Vec2{100.0f, 0.0f};

    // dt choisi pour que accélération * dt = 10 * 0,5 = 5 (scénario de l'exercice)
    const float dt = 5.0f / PLAYER_ACCELERATION;
    player_control_system(registry, dt);

    // La vitesse (100, 0) est purement latérale pour une voiture à 90° : seule
    // l'adhérence la réduit (de PLAYER_GRIP * dt), l'accélération s'y ajoute en y.
    const Vec2 v = registry.get<Velocity>(a).value;
    CHECK_THAT(v.x, WithinAbs(100.0f - PLAYER_GRIP * dt, 1e-3));
    CHECK_THAT(v.y, WithinAbs(5.0f, 1e-3));
}

TEST_CASE("PlayerControlSystem - S recule à l'opposé de l'orientation") {
    Registry registry;
    auto a = make_car(registry, PI / 2.0f, PlayerInput{-1.0f, 0.0f});

    player_control_system(registry, FIXED_DT);

    const Vec2 v = registry.get<Velocity>(a).value;
    CHECK_THAT(v.x, WithinAbs(0.0f, EPS));
    CHECK_THAT(v.y, WithinAbs(-DV, EPS));
    CHECK_THAT(registry.get<Rotation>(a).angle, WithinAbs(PI / 2.0f, EPS));
}

TEST_CASE("PlayerControlSystem - la variation de vitesse a toujours la même norme") {
    Registry registry;
    auto a = make_car(registry, 0.7f, PlayerInput{1.0f, 0.0f});

    player_control_system(registry, FIXED_DT);

    const Vec2 v = registry.get<Velocity>(a).value;
    CHECK_THAT(v.x * v.x + v.y * v.y, WithinAbs(DV * DV, 1e-3));
}

TEST_CASE("PlayerControlSystem - direction : à vitesse nulle, braquer ne tourne pas") {
    Registry registry;
    auto right = make_car(registry, 0.3f, PlayerInput{0.0f, 1.0f});
    auto left = make_car(registry, 0.3f, PlayerInput{0.0f, -1.0f});

    player_control_system(registry, FIXED_DT);

    CHECK(registry.get<Rotation>(right).angle == 0.3f);
    CHECK(registry.get<Rotation>(left).angle == 0.3f);
}

TEST_CASE("PlayerControlSystem - direction : en marche avant, ω = v · tan(δ) / L") {
    Registry registry;
    auto right = make_car(registry, 0.0f, PlayerInput{0.0f, 1.0f});
    auto left = make_car(registry, 0.0f, PlayerInput{0.0f, -1.0f});
    registry.get<Velocity>(right).value = Vec2{10.0f, 0.0f};
    registry.get<Velocity>(left).value = Vec2{10.0f, 0.0f};

    player_control_system(registry, FIXED_DT);

    const float expected = 10.0f * std::tan(PLAYER_MAX_STEERING_ANGLE) / PLAYER_WHEELBASE * FIXED_DT;
    CHECK(registry.get<Rotation>(right).angle > 0.0f);
    CHECK_THAT(registry.get<Rotation>(right).angle, WithinAbs(expected, 1e-6));
    CHECK_THAT(registry.get<Rotation>(left).angle, WithinAbs(-expected, 1e-6));
}

TEST_CASE("PlayerControlSystem - direction : en marche arrière, le même braquage tourne dans l'autre sens") {
    Registry registry;
    auto forward = make_car(registry, 0.0f, PlayerInput{0.0f, 1.0f});
    auto backward = make_car(registry, 0.0f, PlayerInput{0.0f, 1.0f});
    registry.get<Velocity>(forward).value = Vec2{10.0f, 0.0f};
    registry.get<Velocity>(backward).value = Vec2{-10.0f, 0.0f};

    player_control_system(registry, FIXED_DT);

    const float forward_angle = registry.get<Rotation>(forward).angle;
    const float backward_angle = registry.get<Rotation>(backward).angle;
    CHECK(backward_angle < 0.0f);
    CHECK_THAT(backward_angle, WithinAbs(-forward_angle, 1e-6));
}

TEST_CASE("PlayerControlSystem - direction : doubler le braquage ne double pas la rotation (tan)") {
    Registry registry;
    auto half = make_car(registry, 0.0f, PlayerInput{0.0f, 0.5f});
    auto full = make_car(registry, 0.0f, PlayerInput{0.0f, 1.0f});
    registry.get<Velocity>(half).value = Vec2{10.0f, 0.0f};
    registry.get<Velocity>(full).value = Vec2{10.0f, 0.0f};

    player_control_system(registry, FIXED_DT);

    // tan(30°) / tan(15°) ≈ 2,155 : le rapport dépasse 2
    const float ratio = registry.get<Rotation>(full).angle / registry.get<Rotation>(half).angle;
    const float expected = std::tan(PLAYER_MAX_STEERING_ANGLE) / std::tan(PLAYER_MAX_STEERING_ANGLE / 2.0f);
    CHECK(ratio > 2.1f);
    CHECK_THAT(ratio, WithinAbs(expected, 1e-3));
}

TEST_CASE("PlayerControlSystem - direction : la rotation n'entraîne pas la vitesse dans le même tick") {
    Registry registry;
    auto a = make_car(registry, 0.0f, PlayerInput{0.0f, 1.0f});
    registry.get<Velocity>(a).value = Vec2{10.0f, 0.0f};

    player_control_system(registry, FIXED_DT);

    // Le cap a tourné, mais la vitesse reste le long de l'ancien cap (+x) :
    // c'est l'adhérence des ticks suivants qui la réalignera.
    CHECK(registry.get<Rotation>(a).angle > 0.0f);
    CHECK(registry.get<Velocity>(a).value.y == 0.0f);
}

TEST_CASE("PlayerControlSystem - entrée nulle : ne tourne pas, la vitesse ne fait que décroître") {
    Registry registry;
    // Orientée selon la vitesse (45°) : l'adhérence n'intervient pas
    auto a = make_car(registry, PI / 4.0f, PlayerInput{0.0f, 0.0f});
    registry.get<Velocity>(a).value = Vec2{7.0f, 7.0f};

    player_control_system(registry, FIXED_DT);

    CHECK(registry.get<Rotation>(a).angle == PI / 4.0f);
    const Vec2 v = registry.get<Velocity>(a).value;
    CHECK(v.x < 7.0f);
    CHECK_THAT(v.x, WithinAbs(v.y, EPS));  // direction conservée
}

TEST_CASE("PlayerControlSystem - accélérateur relâché : (10, 0) ralentit") {
    Registry registry;
    auto a = make_car(registry, 0.0f, PlayerInput{0.0f, 0.0f});
    registry.get<Velocity>(a).value = Vec2{10.0f, 0.0f};

    player_control_system(registry, FIXED_DT);

    const Vec2 v = registry.get<Velocity>(a).value;
    CHECK_THAT(v.x, WithinAbs(10.0f - PLAYER_DECELERATION * FIXED_DT, EPS));
    CHECK_THAT(v.y, WithinAbs(0.0f, EPS));
}

TEST_CASE("PlayerControlSystem - accélérateur relâché : (0, -10) diminue en norme, même direction") {
    Registry registry;
    auto a = make_car(registry, -PI / 2.0f, PlayerInput{0.0f, 0.0f});  // regarde vers le haut
    registry.get<Velocity>(a).value = Vec2{0.0f, -10.0f};

    player_control_system(registry, FIXED_DT);

    const Vec2 v = registry.get<Velocity>(a).value;
    CHECK_THAT(v.x, WithinAbs(0.0f, EPS));
    CHECK_THAT(v.y, WithinAbs(-(10.0f - PLAYER_DECELERATION * FIXED_DT), EPS));
}

TEST_CASE("PlayerControlSystem - vitesse nulle : reste nulle") {
    Registry registry;
    auto a = make_car(registry, 0.0f, PlayerInput{0.0f, 0.0f});

    player_control_system(registry, FIXED_DT);

    CHECK(registry.get<Velocity>(a).value.x == 0.0f);
    CHECK(registry.get<Velocity>(a).value.y == 0.0f);
}

TEST_CASE("PlayerControlSystem - vitesse très faible : s'arrête sans repartir en sens inverse") {
    Registry registry;
    auto a = make_car(registry, 0.0f, PlayerInput{0.0f, 0.0f});
    registry.get<Velocity>(a).value = Vec2{0.001f, -0.002f};

    // dt énorme : la décélération dépasse largement la vitesse
    player_control_system(registry, 10.0f);

    CHECK(registry.get<Velocity>(a).value.x == 0.0f);
    CHECK(registry.get<Velocity>(a).value.y == 0.0f);
}

TEST_CASE("PlayerControlSystem - relâcher Z finit par immobiliser la voiture") {
    Registry registry;
    auto a = make_car(registry, 0.0f, PlayerInput{0.0f, 0.0f});
    registry.get<Velocity>(a).value = Vec2{10.0f, 0.0f};

    float previous = 10.0f;
    for (int i = 0; i < 200; ++i) {  // 10 / 5 = 2 s = 120 ticks
        player_control_system(registry, FIXED_DT);
        const float x = registry.get<Velocity>(a).value.x;
        CHECK(x >= 0.0f);
        CHECK(x <= previous);
        previous = x;
    }
    CHECK(registry.get<Velocity>(a).value.x == 0.0f);
    CHECK(registry.get<Velocity>(a).value.y == 0.0f);
}

TEST_CASE("PlayerControlSystem - la décélération ne s'applique pas quand Z est maintenu") {
    Registry registry;
    auto a = make_car(registry, 0.0f, PlayerInput{1.0f, 0.0f});
    registry.get<Velocity>(a).value = Vec2{10.0f, 0.0f};

    player_control_system(registry, FIXED_DT);

    CHECK_THAT(registry.get<Velocity>(a).value.x, WithinAbs(10.0f + DV, EPS));
}

TEST_CASE("PlayerControlSystem - chaque entité suit sa propre commande") {
    Registry registry;
    auto a = make_car(registry, 0.0f, PlayerInput{1.0f, 0.0f});
    auto b = make_car(registry, PI, PlayerInput{0.0f, 1.0f});
    registry.get<Velocity>(b).value = Vec2{-10.0f, 0.0f};  // roule vers l'avant (cap = π)

    auto c = registry.create();
    registry.emplace<Velocity>(c, Vec2{5.0f, 2.0f});

    player_control_system(registry, FIXED_DT);

    CHECK_THAT(registry.get<Velocity>(a).value.x, WithinAbs(DV, EPS));
    CHECK(registry.get<Rotation>(a).angle == 0.0f);

    // b ne fait que tourner : pas d'accélération, seulement la décélération passive
    CHECK_THAT(registry.get<Velocity>(b).value.x, WithinAbs(-(10.0f - PLAYER_DECELERATION * FIXED_DT), EPS));
    const float b_turn = 10.0f * std::tan(PLAYER_MAX_STEERING_ANGLE) / PLAYER_WHEELBASE * FIXED_DT;
    CHECK_THAT(registry.get<Rotation>(b).angle, WithinAbs(PI + b_turn, 1e-6));

    CHECK(registry.get<Velocity>(c).value.x == 5.0f);
    CHECK(registry.get<Velocity>(c).value.y == 2.0f);
}

TEST_CASE("PlayerControlSystem - il faut PlayerInput, Rotation et Velocity") {
    Registry registry;
    player_control_system(registry, FIXED_DT);  // registre vide

    // Sans Rotation : pas de direction, l'entité n'est pas pilotée
    auto no_rotation = registry.create();
    registry.emplace<PlayerInput>(no_rotation, PlayerInput{1.0f, 1.0f});
    registry.emplace<Velocity>(no_rotation, Vec2{3.0f, -4.0f});

    // Sans Velocity : la rotation ne bouge pas non plus
    auto no_velocity = registry.create();
    registry.emplace<PlayerInput>(no_velocity, PlayerInput{1.0f, 1.0f});
    registry.emplace<Rotation>(no_velocity, 0.0f);

    player_control_system(registry, FIXED_DT);

    CHECK(registry.get<Velocity>(no_rotation).value.x == 3.0f);
    CHECK(registry.get<Velocity>(no_rotation).value.y == -4.0f);
    CHECK(registry.get<Rotation>(no_velocity).angle == 0.0f);
    CHECK_FALSE(registry.has<Velocity>(no_velocity));
}

TEST_CASE("PlayerControlSystem - décélération passive : drop = 2 (dt = 0,4)") {
    constexpr float dt = 0.4f;  // PLAYER_DECELERATION * dt = 2
    static_assert(PLAYER_DECELERATION == 5.0f);

    Registry registry;
    auto a = make_car(registry, std::atan2(4.0f, 3.0f), PlayerInput{0.0f, 0.0f});  // alignée sur la vitesse
    auto b = make_car(registry, 0.0f, PlayerInput{0.0f, 0.0f});
    auto c = make_car(registry, 0.0f, PlayerInput{0.0f, 0.0f});
    registry.get<Velocity>(a).value = Vec2{3.0f, 4.0f};  // norme 5 -> 3, même direction
    registry.get<Velocity>(b).value = Vec2{1.0f, 0.0f};  // norme 1 < drop -> arrêt
    registry.get<Velocity>(c).value = Vec2{0.0f, 0.0f};

    player_control_system(registry, dt);

    CHECK_THAT(registry.get<Velocity>(a).value.x, WithinAbs(1.8f, EPS));
    CHECK_THAT(registry.get<Velocity>(a).value.y, WithinAbs(2.4f, EPS));
    CHECK_THAT(registry.get<Velocity>(b).value.x, WithinAbs(0.0f, EPS));
    CHECK_THAT(registry.get<Velocity>(b).value.y, WithinAbs(0.0f, EPS));
    CHECK_THAT(registry.get<Velocity>(c).value.x, WithinAbs(0.0f, EPS));
    CHECK_THAT(registry.get<Velocity>(c).value.y, WithinAbs(0.0f, EPS));
}

TEST_CASE("decompose_velocity - vitesse (10, 5) selon l'orientation") {
    const Vec2 v{10.0f, 5.0f};
    const float s2 = std::sqrt(2.0f) / 2.0f;

    SECTION("0° : avant = +x, côté = +y") {
        const auto d = decompose_velocity(v, 0.0f);
        CHECK_THAT(d.longitudinal, WithinAbs(10.0f, EPS));
        CHECK_THAT(d.lateral, WithinAbs(5.0f, EPS));
    }
    SECTION("90° : avant = +y, côté = -x") {
        const auto d = decompose_velocity(v, PI / 2.0f);
        CHECK_THAT(d.longitudinal, WithinAbs(5.0f, EPS));
        CHECK_THAT(d.lateral, WithinAbs(-10.0f, EPS));
    }
    SECTION("45°") {
        const auto d = decompose_velocity(v, PI / 4.0f);
        CHECK_THAT(d.longitudinal, WithinAbs(15.0f * s2, EPS));   // ≈ 10,607
        CHECK_THAT(d.lateral, WithinAbs(-5.0f * s2, EPS));        // ≈ -3,536
    }
    SECTION("la norme est conservée : long² + lat² = |v|²") {
        const auto d = decompose_velocity(v, 0.7f);
        CHECK_THAT(d.longitudinal * d.longitudinal + d.lateral * d.lateral, WithinAbs(125.0f, 1e-3));
    }
}

TEST_CASE("recompose_velocity - inverse de decompose_velocity pour (10, 5)") {
    const Vec2 v{10.0f, 5.0f};
    const float angle = GENERATE(0.0f, PI / 4.0f, PI / 2.0f);
    CAPTURE(angle);

    const Vec2 back = recompose_velocity(decompose_velocity(v, angle), angle);

    CHECK_THAT(back.x, WithinAbs(v.x, EPS));
    CHECK_THAT(back.y, WithinAbs(v.y, EPS));
}

TEST_CASE("PlayerControlSystem - adhérence puis décélération, accélérateur relâché") {
    static_assert(PLAYER_GRIP == 20.0f && PLAYER_DECELERATION == 5.0f);
    constexpr float dt = 0.1f;  // PLAYER_GRIP * dt = 2

    Registry registry;
    auto a = make_car(registry, 0.0f, PlayerInput{0.0f, 0.0f});
    registry.get<Velocity>(a).value = Vec2{0.0f, 5.0f};  // purement latérale

    player_control_system(registry, dt);

    // Adhérence : (0, 5) -> (0, 3). Puis throttle == 0 : la norme perd
    // PLAYER_DECELERATION * dt = 0,5, direction conservée -> (0, 2,5).
    const float after_grip = 5.0f - PLAYER_GRIP * dt;
    const float expected = after_grip - PLAYER_DECELERATION * dt;
    REQUIRE_THAT(after_grip, WithinAbs(3.0f, EPS));
    const Vec2 v = registry.get<Velocity>(a).value;
    CHECK_THAT(v.x, WithinAbs(0.0f, EPS));
    CHECK_THAT(v.y, WithinAbs(expected, EPS));
}

TEST_CASE("PlayerControlSystem - adhérence forte, accélérateur relâché : pas d'inversion latérale") {
    Registry registry;
    auto pos = make_car(registry, 0.0f, PlayerInput{0.0f, 0.0f});
    auto neg = make_car(registry, 0.0f, PlayerInput{0.0f, 0.0f});
    // Composante longitudinale pour que la décélération ne remette pas tout à zéro
    registry.get<Velocity>(pos).value = Vec2{10.0f, 0.5f};
    registry.get<Velocity>(neg).value = Vec2{10.0f, -0.5f};

    player_control_system(registry, 1.0f);  // PLAYER_GRIP * dt = 20 >> 0,5

    // Latérale annulée (pas -19,5 / +19,5), puis norme 10 -> 5 le long de l'axe avant
    for (auto e : {pos, neg}) {
        const Vec2 v = registry.get<Velocity>(e).value;
        CHECK(v.y == 0.0f);
        CHECK_THAT(v.x, WithinAbs(10.0f - PLAYER_DECELERATION, EPS));
    }
}

TEST_CASE("PlayerControlSystem - adhérence : la latérale décroît vers 0 sans jamais changer de signe") {
    Registry registry;
    auto a = make_car(registry, PI / 4.0f, PlayerInput{0.0f, 0.0f});
    registry.get<Velocity>(a).value = recompose_velocity({8.0f, 3.0f}, PI / 4.0f);

    float previous = 3.0f;
    for (int i = 0; i < 30; ++i) {
        player_control_system(registry, FIXED_DT);
        const float lateral = decompose_velocity(registry.get<Velocity>(a).value, PI / 4.0f).lateral;
        CHECK(lateral >= -EPS);
        CHECK(lateral <= previous + EPS);
        previous = lateral;
    }
    CHECK_THAT(previous, WithinAbs(0.0f, EPS));  // 3 / (20 / 60) = 9 ticks suffisent
}

TEST_CASE("PlayerControlSystem - adhérence : atténue la vitesse latérale, garde la longitudinale") {
    Registry registry;
    // Voiture à 0° (avant = +x, côté = +y), throttle à 1 pour éviter la décélération passive
    auto a = make_car(registry, 0.0f, PlayerInput{1.0f, 0.0f});
    registry.get<Velocity>(a).value = Vec2{10.0f, 5.0f};
    const float dt = 0.1f;  // PLAYER_GRIP * dt = 2

    player_control_system(registry, dt);

    const Vec2 v = registry.get<Velocity>(a).value;
    CHECK_THAT(v.x, WithinAbs(10.0f + PLAYER_ACCELERATION * dt, EPS));  // longitudinale : seule l'accélération
    CHECK_THAT(v.y, WithinAbs(5.0f - PLAYER_GRIP * dt, EPS));           // latérale : 5 -> 3
}

TEST_CASE("PlayerControlSystem - adhérence : le signe de la vitesse latérale ne s'inverse jamais") {
    Registry registry;
    auto a = make_car(registry, 0.0f, PlayerInput{1.0f, 0.0f});
    auto b = make_car(registry, 0.0f, PlayerInput{1.0f, 0.0f});
    registry.get<Velocity>(a).value = Vec2{0.0f, 0.5f};
    registry.get<Velocity>(b).value = Vec2{0.0f, -0.5f};

    player_control_system(registry, 1.0f);  // PLAYER_GRIP * dt >> 0,5

    CHECK_THAT(registry.get<Velocity>(a).value.y, WithinAbs(0.0f, EPS));
    CHECK_THAT(registry.get<Velocity>(b).value.y, WithinAbs(0.0f, EPS));
}

TEST_CASE("PlayerControlSystem - adhérence : une vitesse purement longitudinale est inchangée") {
    Registry registry;
    auto a = make_car(registry, PI / 2.0f, PlayerInput{1.0f, 0.0f});
    registry.get<Velocity>(a).value = Vec2{0.0f, 10.0f};

    player_control_system(registry, FIXED_DT);

    CHECK_THAT(registry.get<Velocity>(a).value.x, WithinAbs(0.0f, EPS));
    CHECK_THAT(registry.get<Velocity>(a).value.y, WithinAbs(10.0f + DV, EPS));
}

TEST_CASE("PlayerControlSystem - exercice 17 : la rotation dépend de la vitesse longitudinale") {
    Registry registry;
    auto still = make_car(registry, 0.0f, PlayerInput{0.0f, 1.0f});
    auto slow = make_car(registry, 0.0f, PlayerInput{0.0f, 1.0f});
    auto fast = make_car(registry, 0.0f, PlayerInput{0.0f, 1.0f});
    auto reverse = make_car(registry, 0.0f, PlayerInput{0.0f, 1.0f});
    registry.get<Velocity>(slow).value = Vec2{10.0f, 0.0f};
    registry.get<Velocity>(fast).value = Vec2{20.0f, 0.0f};
    registry.get<Velocity>(reverse).value = Vec2{-10.0f, 0.0f};

    player_control_system(registry, FIXED_DT);

    // La rotation est calculée avant la décélération passive : on attend les vitesses initiales.
    const float turn_at_10 = 10.0f * std::tan(PLAYER_MAX_STEERING_ANGLE) / PLAYER_WHEELBASE * FIXED_DT;
    const float d_still = registry.get<Rotation>(still).angle;
    const float d_slow = registry.get<Rotation>(slow).angle;
    const float d_fast = registry.get<Rotation>(fast).angle;
    const float d_reverse = registry.get<Rotation>(reverse).angle;

    CHECK_THAT(d_still, WithinAbs(0.0f, 1e-6));

    CHECK(d_slow > 0.0f);
    CHECK_THAT(d_slow, WithinAbs(turn_at_10, 1e-6));

    CHECK_THAT(d_fast, WithinAbs(2.0f * d_slow, 1e-6));

    CHECK(d_reverse < 0.0f);
    CHECK_THAT(d_reverse, WithinAbs(-d_slow, 1e-6));
}
