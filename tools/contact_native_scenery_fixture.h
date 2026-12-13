#pragma once
// Compile the actual native collector and receiver schemas in the isolated
// adapter fixtures. Neither fixture has submitted a held-blade scenery stroke.
// Any attempt to consume or dispatch one is a real failure.
#include "../mod/src/scenery_probe.h"
#include "../mod/src/scenery_recipient.h"
#include "../mod/src/scabbard_scene_link.h"
static std::atomic<int> g_vrKatanaDrawn{0};
namespace fp {
static std::atomic<int> rigKind{655};
namespace contacts {
static std::atomic<unsigned> probeAvailable{0},probeBonks{0},probeCreated{0},probeNoMotion{0},probeReplaced{0};
static bool popSceneryProbe(u64,scenery_probe::Batch &){assert(false&&"unexpected scenery probe");return false;}
static void commitSceneryContacts(const scenery_strike::TrialContacts &){assert(false&&"unexpected scenery contact");}
}
}
