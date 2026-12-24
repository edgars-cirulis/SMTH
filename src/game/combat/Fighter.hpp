#pragma once

#include "game/SwingStyle.hpp"
#include "game/items/Items.hpp"
#include "game/progress/Skills.hpp"

#include <optional>

namespace Game {
struct Blow {
    SwingStyle style = SwingStyle::Punch;
    float seconds = 0.28f;
    float power = 1.0f;
    float push = 5.0f;
    float stagger = 0.22f;
    double reach = 3.3;
    bool heavy = false;
    bool sweeping = false;
    int step = 0;
};

enum class Defence : std::uint8_t { None, Blocked, Broken, Parried, Dodged };

struct Outcome {
    Defence kind = Defence::None;
    float damage = 0.0f;
};

class Fighter {
   public:
    static constexpr float kFullStamina = 100.0f;

    void tick(float seconds, bool endless);
    bool runs(float seconds, const Skills& skills, bool endless);

    std::optional<Blow> strike(ToolKind weapon, const Skills& skills, bool endless);
    void charge(float seconds);
    std::optional<Blow> release(ToolKind weapon, const Skills& skills, bool endless);
    void cancel() noexcept { charged = 0.0f; }
    void guard(bool raised) noexcept;
    bool dodge(const Skills& skills, bool endless);
    Outcome defend(float damage, bool fromFront, bool shielded, const Skills& skills, bool endless);
    float spendRiposte() noexcept;
    bool cast(float effort, float seconds, bool endless);
    void refresh(float amount) noexcept;
    void rest(float seconds) noexcept { resting = seconds; }

    float stamina() const noexcept { return energy; }
    bool winded() const noexcept { return empty; }
    float chargeShare() const noexcept;
    bool guarding() const noexcept { return raisedFor >= 0.0f; }
    bool untouchable() const noexcept { return evading > 0.0f; }
    bool ready() const noexcept { return resting <= 0.0f; }

   private:
    bool spend(float amount, bool endless) noexcept;

    float energy = kFullStamina;
    float pause = 0.0f;
    float resting = 0.0f;
    float charged = 0.0f;
    float comboClock = 0.0f;
    float raisedFor = -1.0f;
    float evading = 0.0f;
    float dodgeRest = 0.0f;
    float riposte = 0.0f;
    int combo = 0;
    bool empty = false;
};
}
