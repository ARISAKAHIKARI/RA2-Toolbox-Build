#pragma once
namespace featureavailability {
// v1.0.38-pre.1: retain the controls and implementation for later evaluation.
inline constexpr bool SceneRefresh=false,ViewZoom=true; // opt-in experimental native display resize
// Temporarily unavailable at the user's request. Runtime admission must also
// enforce these gates when old settings or stale mailboxes still request them.
inline constexpr bool AutoCS=false,InfantryForcedEntry=false;
// Variant selection is a one-shot command on the game thread, not an
// unsupported per-frame asynchronous projection.
inline constexpr bool VariantSelection=true;
// Candidate geometry and panel state exist; do not enable until the native
// pre-fire and wave-lifetime contract is implemented and verified.
inline constexpr bool DolphinPierce=true; // Explicit per-unit experimental native event mode
// Explicit opt-in stationary forward cell attack; independent of target piercing.
inline constexpr bool DolphinForward=true;
inline constexpr int refreshMode(int requested){return SceneRefresh&&requested>=0&&requested<=3?requested:0;}
inline constexpr int zoomPercent(int requested){return ViewZoom?requested:100;}
}
