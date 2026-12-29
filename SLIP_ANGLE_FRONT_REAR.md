# Front/Rear Slip Angle Overlay

An advanced overlay that displays **front and rear axle slip angles separately**, providing deep insight into vehicle dynamics and handling balance.

## Why Front/Rear Matters

Body slip angle (simple slip angle) only tells you the car's overall attitude. **Front and rear slip angles tell you HOW the car is sliding**, which reveals:

- **Understeer**: Front slip angle > rear slip angle (front loses grip first)
- **Oversteer**: Rear slip angle > front slip angle (rear loses grip first)
- **Neutral**: Front and rear slip angles are similar (balanced car)

This is the data professional race engineers use to tune suspension and setup.

## The Physics

### How It Works

When a car corners, it rotates (yaws) around its center of gravity. This rotation causes different parts of the car to have different lateral velocities:

```
Front axle lateral velocity = CG lateral velocity + (yaw_rate × distance_to_front)
Rear axle lateral velocity  = CG lateral velocity - (yaw_rate × distance_to_rear)
```

**Slip angle at each axle** is the angle between:
1. The direction the tire is pointing
2. The direction the tire is actually traveling

### The Math

**Rear slip angle:**
```
v_rear_y = vy - yaw_rate × cg_to_rear_axle
v_rear_x = vx
rear_slip = atan2(v_rear_y, v_rear_x)
```

**Front slip angle:**
```
v_front_y = vy + yaw_rate × cg_to_front_axle
v_front_x = vx
front_slip = atan2(v_front_y, v_front_x) - steering_angle
```

Note: Front slip angle subtracts the steering angle because the front wheels are steered.

## Visual Display

### Graph Elements

The graph shows absolute slip angles from 0 (bottom) to 8 degrees (top). Larger angles are cut off at the top.

- **Orange line**: Front axle slip angle
- **Blue line**: Rear axle slip angle
- **Orange area**: The gap while the front slips more (understeer), at 75% opacity unless you change "Opacity of the slip angle" in the window
- **Blue area**: The gap while the rear slips more (oversteer), at the same opacity
- **Gray lines**: 10, 50 and 90% of the height, so 0.8, 4 and 7.2 degrees. The middle one is the brightest. Every panel has the same three, whatever its graphs
- **Border**: Two pixels, almost white, with round corners, at 90% opacity unless you change "Opacity of the border". Everything else is drawn inside it

In the background of a panel, for example the reference lap behind your own, slip angle is drawn as the areas only, at 25% opacity and in slightly washed-out colors (orange `#f09a45`, blue `#6398ee`). The front and rear lines aren't drawn for it, and the color settings below don't change it. Everything in the background is drawn before the foreground.

The lines are averaged over 0.1 s (at 60 Hz), evenly before and after each point, so they aren't delayed. The newest 0.05 s can still change slightly.

- **Top-left text**: Current numeric values (hidden by default; set `show_readout` to `true`)
  - `F: +3.2°` - Front slip angle
  - `R: +5.8°` - Rear slip angle
  - `Oversteer/Understeer/Neutral` - Balance indicator

### Reading the Graph

**Both lines near the bottom:**
- Car has good grip, minimal sliding

**Both lines move together:**
- Car is sliding but balanced (neutral)

**Orange line (front) is higher:**
- Front tires losing grip → **Understeer**
- Car won't turn as much as you want
- Need to slow down or reduce steering input

**Blue line (rear) is higher:**
- Rear tires losing grip → **Oversteer**
- Back end sliding out
- Need to catch the slide with counter-steering

**Lines crossing:**
- Transitional handling (e.g., mid-corner balance shift)

## Default Configuration

- **Hotkey**: `Ctrl+Shift+S`
- **Time shown**: 40 seconds, whatever the width (`duration_s`, range 1–120). `Ctrl+Shift+]` shows less, so it scrolls faster, `Ctrl+Shift+[` more; each press changes it by `duration_step_s`, default 2, and writes the new value to `%TEMP%\slide-guide-overlays.log`. A `scroll_speed` from an older version is converted once, so that the first stack shows the same time as before
- **Size**: 400x200 pixels
- **Range**: 0 to 8 degrees
- **Front color**: Orange (#FF8000)
- **Rear color**: Blue (#3380FF)
- **Areas between the lines**: the same colors at 75%

## Configuration

Edit `config.json`:

```json
"OverlaySlipAngleFrontRear": {
    "enabled": true,
    "toggle_hotkey": "shift-ctrl-s",
    "scroll_faster_hotkey": "shift-ctrl-]",
    "scroll_slower_hotkey": "shift-ctrl-[",
    "duration_s": 40,
    "duration_step_s": 2,

    // Car geometry (IMPORTANT - tune these for accuracy!)
    "cg_to_front_axle_m": 1.3,      // Distance from CG to front axle (meters)
    "cg_to_rear_axle_m": 1.4,       // Distance from CG to rear axle (meters)
    "steering_ratio": 14.0,         // Steering wheel turns per road wheel turn

    // Visual settings
    "line_thickness": 2.0,
    "front_slip_col": [1.0, 0.5, 0.0, 0.9],    // Orange, also the understeer area
    "rear_slip_col": [0.2, 0.5, 1.0, 0.9],     // Blue, also the oversteer area

    // Behavior
    "slip_scale_deg": 8.0,          // Top of the graph
    "show_balance_fill": true,      // The areas between the lines, in the foreground
    "show_readout": false,          // Current numeric values, top left
    "show_balance_indicator": true  // Shows "Understeer/Oversteer/Neutral"
}
```

Earlier versions used `max_angle_deg`, `target_zone_min_deg`, `target_zone_max_deg`, `target_zone_col`, `balance_fill_threshold_deg`, `understeer_fill_col`, `oversteer_fill_col`, `green_zone_min_deg`, `green_zone_max_deg`, `green_zone_col`, `show_target_zones`, `centerline_col`, `corner_radius` and the `warning_*` settings. They are ignored and can be deleted.

## Tuning for Your Car

The default values are reasonable approximations, but for **maximum accuracy**, tune these parameters for each car:

### 1. Finding CG Position

**Method 1 - Weight Distribution:**
- If car is 60% front / 40% rear weight
- And wheelbase is 2.7m
- Then: `cg_to_rear_axle_m = 0.60 × 2.7 = 1.62m`
- And: `cg_to_front_axle_m = 0.40 × 2.7 = 1.08m`

**Method 2 - Visual Tuning:**
1. Drive steady-state circles at constant speed
2. Adjust `cg_to_front_axle_m` and `cg_to_rear_axle_m` until:
   - Front and rear slip angles are similar in a neutral car
   - The balance indicator matches the car's known behavior

**Typical Values:**
- **Sports cars**: Front 1.1-1.3m, Rear 1.3-1.6m
- **Formula cars**: Front 1.0-1.2m, Rear 0.9-1.3m
- **NASCAR**: Front 1.4-1.5m, Rear 1.4-1.5m
- **GT3 cars**: Front 1.2-1.4m, Rear 1.3-1.5m

### 2. Finding Steering Ratio

**Typical Values:**
- **Road cars**: 14:1 to 16:1
- **Sports cars**: 12:1 to 15:1
- **Formula cars**: 10:1 to 13:1
- **NASCAR**: 12:1 to 14:1

**Visual Tuning Method:**
1. Drive straight, then make gentle lane changes
2. Front slip angle should be small (< 2°) during lane changes
3. If front slip angle is too large, increase `steering_ratio`
4. If front slip angle doesn't move enough, decrease `steering_ratio`

## Practical Usage

### Setup Tuning

**Reduce Understeer:**
- If front slip angle consistently > rear slip angle
- Try: softer front springs, stiffer rear ARB, more front downforce

**Reduce Oversteer:**
- If rear slip angle consistently > front slip angle
- Try: softer rear springs, stiffer front ARB, more rear downforce

**Analyze Corner Balance:**
- Entry: Which end loses grip first when braking?
- Mid: Which end has more slip at apex?
- Exit: Which end limits your throttle application?

### Driving Technique

**Smooth Cornering:**
- Both lines should rise/fall smoothly
- Sudden jumps = too aggressive inputs

**Trail Braking:**
- Watch rear slip angle increase as you release brake
- If it spikes suddenly, you're too aggressive

**Throttle Control:**
- Rear slip angle increases with throttle (RWD)
- Stay within the limit by watching the trace

**Catching Slides:**
- If rear slip exceeds front by >5°, you're oversteering
- Counter-steer and modulate throttle

### Practice Exercises

1. **Consistency drill**: Try to make identical traces for 5 consecutive laps
2. **Balance drill**: Practice keeping front and rear slip angles equal
3. **Limit drill**: Find the maximum slip angles before losing grip
4. **Recovery drill**: Intentionally exceed limits, then smoothly recover

## Interpreting Specific Patterns

### Both lines flat (near zero)
- Driving well within limits
- Good for learning racing line, but not at the limit

### Front > Rear (orange higher than blue)
- **Understeer**
- Front tires at their limit
- Solution: Slow down entry, less steering, or setup changes

### Rear > Front (blue higher than orange)
- **Oversteer**
- Rear tires at their limit
- Solution: Less throttle (RWD), counter-steer, or setup changes

### Both lines high but equal
- **Neutral handling at the limit**
- Perfect! This is the fastest way through a corner
- Both ends working equally hard

### Lines diverging mid-corner
- Balance shift (weight transfer, aero effects, camber change)
- Normal in many cars, can be tuned with setup

### Oscillating lines
- Car unstable, possibly on/off kerbs or fighting the car
- Smooth inputs for stable traces

## Limitations & Notes

### Accuracy Depends On:
1. **Correct geometry parameters** - Tune for each car!
2. **Steering ratio** - Critical for front slip accuracy
3. **Speed** - Low speeds (<5 m/s) may be noisy
4. **Straight running** - CG position affects straight-line readings less

### What It Doesn't Show:
- **Individual wheel slip** (only axle averages)
- **Slip ratio** (longitudinal slip from acceleration/braking)
- **Tire saturation** (these are geometric angles, not force measurements)

### Telemetry Limitations:
- Uses 60 Hz data (smooth enough for visualization)
- 360 Hz data available but not currently implemented
- Assumes small angle approximations (valid for most racing)

## Comparison with Body Slip Angle

**Body slip angle** (a single whole-car angle; this project no longer has an overlay for it) shows:
- Overall car attitude
- Simple, single value
- Good for basic sliding indication

**Front/Rear slip angles** (Ctrl+Shift+S) show:
- Which end is sliding more
- Understeer/oversteer diagnosis
- Setup tuning information
- More complex but much more informative

**Recommendation**: Use both!
- Body slip angle for basic feedback
- Front/rear slip for detailed analysis and setup work

## Technical Details

### Data Sources
- `ir_VelocityX`, `ir_VelocityY` - Velocity at CG (60 Hz)
- `ir_YawRate` - Rotation rate (60 Hz)
- `ir_SteeringWheelAngle` - Steering input (60 Hz)

### Calculation Performance
- ~3 floating point operations per frame
- Negligible CPU impact (<0.01%)
- No heap allocations during runtime

### Coordinate System
- X = forward (car's nose direction)
- Y = left (driver's left)
- Z = up
- Yaw rate: positive = turning left

## Advanced: Understanding the Balance Number

The balance indicator compares `|front_slip| - |rear_slip|`:

```
Difference > +1.5°  → "Understeer"  (orange)
-1.5° to +1.5°      → "Neutral"     (green)
Difference < -1.5°  → "Oversteer"   (red)
```

The 1.5° threshold is configurable if you want more/less sensitivity.

## Troubleshooting

**Front slip angle seems wrong:**
- Check `steering_ratio` - most common issue
- Try values between 10-16

**Both angles similar but car clearly understeers:**
- Adjust `cg_to_front_axle_m` (increase) or `cg_to_rear_axle_m` (decrease)
- Or: your car really is neutral and you just need more speed!

**Values jump around at low speed:**
- Normal due to numerical precision at very low velocities
- Only trust readings above ~5 m/s (~11 mph)

**Balance indicator stuck on one mode:**
- Car genuinely has that characteristic
- Or: geometry parameters need tuning

**Lines inverted (rear moves when front should):**
- Check you didn't swap `cg_to_front_axle_m` and `cg_to_rear_axle_m`

## Future Enhancements

Possible additions:
- Auto-detect car geometry from telemetry or database
- Show slip ratio (longitudinal) vs slip angle
- Scatter plot: front vs rear slip angle
- Lateral acceleration overlay
- Export data for external analysis
- Per-wheel slip angles (would need wheel position data)
