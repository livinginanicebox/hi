# Measurement specification

## Geometry scan

The scanner reads initial `GameObject` positions, object types, IDs and bounding rectangle sizes from `PlayLayer::m_objects`. It runs once after `PlayLayer::init`. No level downloads or decoding of untrusted remote data are needed. Decoration remains in the object count but is excluded from playable X extent and density calculations. Trigger nodes count separately, but do not expand that extent unless their object type is independently gameplay-relevant.

Definitions:

- `L`: gameplay-object X extent (including half bounding widths).
- `U = max(1, L / 1000)`.
- `H, O, P`: hazard (including animated hazard), orb and portal counts.
- `S`: floor-indexed 10th percentile of **distinct adjacent hazard center X gaps > 1 unit**. Zero means unavailable. This is horizontal spacing, not collision clearance.

Structural demand:

```
D = clamp(14 ln(1 + H/U) + 7 ln(1 + O/U) + 5 ln(1 + P/U)
          + (S > 0 ? 12 / (1 + S/30) : 0), 0, 100)
```

An empty/no-hazard/no-orb layout has demand zero. Coefficients are heuristic, not trained on community ratings. Speed, gravity, mini state, dual coordination, moving geometry and trigger execution are NOT solved by this formula. Do not interpret `D` as a star rating or the full difficulty of a level. Vertical layouts and stacked objects in particular can have misleading X-spacing.

## Completed-run references

The first eligible classic completion records delivered button-1 transitions. Each edge stores simulation time (`m_gameState.m_levelTime`), down/up, player and game mode. Input-repeat events are filtered using held state. A completion reference does not contain X/Y positions or automated playback commands. References are only learned if the run remained in normal mode, from the beginning, without StartPos, editor test, built-in replay or the edge cap. Other mods can bypass these checks; no anti-cheat claim is made.

On a later attempt, independently partition edges by `(player, mode, down/up)` and align chronologically:

1. Ignore future reference and attempt edges after the current simulation time.
2. Use a catchment of `max(150 ms, 2 * user tolerance)`.
3. Events outside the catchment count as missing/extra. If the next chronological event is closer, skip the present event as missing/extra, then continue. Otherwise match and advance both cursors. This is bounded-lookahead greedy matching, **not global optimal sequence alignment**.
4. A match contributes signed error `attempt - reference`, absolute error and an in-tolerance count.
5. For clicks and releases separately:

```
percentage = 100 * in_tolerance / (matched + missing + extra)
MAE        = sum(abs(error_ms)) / matched
bias       = sum(error_ms) / matched
```

With no observed/expected edges the HUD says `--`, not 100%. The report says no edges yet. The tolerance (default +/-25 ms, adjustable 5–150 ms) is a user-selected consistency target, **not a measured input window**. Inputs delivered within a single simulation tick have that tick's timestamp; this is not hardware-latency instrumentation. Early/late drift, speed-altering mods, different valid routes, checkpoint state or a different device's latency may affect results.

## Database matching

For each scanned level, construct this feature vector:

```
[ln(1+H/U), ln(1+S/30), ln(1+O/U), ln(1+P/U), ln(1+L/1000), D/25]
```

Square and sum feature differences. If **both** levels have at least two usable same-player reference edges, also add `2 * ln(Ca/Cb)^2`, where `C` is the 10th percentile inter-edge interval in ms (per player, pooled). Show `100 * exp(-sqrt(sum/6))` as a **similarity index**, not a statistical probability. Return the top five, excluding the same layout identity and separating platformer/classic.

Missing training data does not become zero-precision data: cadence is omitted altogether when unavailable. This means rankings can change after you complete more levels. The database deliberately starts empty rather than shipping unsupported numbers attributed to famous levels.
