// Game event names (diagnostics, logs, tests).
#include "game/shared/game_events.h"

namespace game {

const char* game_event_name(GameEventType type) {
    switch (type) {
        case GameEventType::None: return "none";
        case GameEventType::Sound: return "sound";
        case GameEventType::Fx: return "fx";
        case GameEventType::Impact: return "impact";
        case GameEventType::DamageTaken: return "damage_taken";
        case GameEventType::Kill: return "kill";
        case GameEventType::Footstep: return "footstep";
        case GameEventType::Jump: return "jump";
        case GameEventType::Land: return "land";
        case GameEventType::ItemSwitch: return "item_switch";
        case GameEventType::MoverStart: return "mover_start";
        case GameEventType::MoverStop: return "mover_stop";
        case GameEventType::Spawn: return "spawn";
        case GameEventType::Teleport: return "teleport";
        case GameEventType::Break: return "break";
        case GameEventType::Water: return "water";
        case GameEventType::LightStyle: return "light_style";
        case GameEventType::Use: return "use";
        case GameEventType::Message: return "message";
        case GameEventType::Spell: return "spell";
        case GameEventType::ItemPickup: return "item_pickup";
        case GameEventType::ItemDrop: return "item_drop";
        case GameEventType::Mode: return "mode";
        case GameEventType::Count: break;
    }
    return "?";
}

}  // namespace game
