# Slip Angle Overlay

A new time-series graph overlay that displays vehicle slip angle in real-time.

## What is Slip Angle?

Slip angle (also called "body slip angle" or "attitude angle") is the difference between:
- The direction the car is pointing (heading)
- The direction the car is actually traveling (velocity vector)

When a car is sliding sideways through a corner, it has a non-zero slip angle. This overlay helps you:
- See exactly how much the car is sliding
- Understand oversteer/understeer dynamics
- Practice smooth, consistent cornering
- Identify when you're at the limit of grip

## Features

### Visual Elements

1. **Time-Series Graph**: Horizontal scrolling graph showing slip angle history
   - X-axis: Time (scrolls right to left)
   - Y-axis: Slip angle (configurable range, default ±20°)

2. **Center Line**: Gray horizontal line at 0° (no slip)

3. **Warning Zones**: Light red zones indicating high slip angles
   - Top zone: Car sliding left
   - Bottom zone: Car sliding right

4. **Current Value Display**: Shows current slip angle in degrees in top-right corner

5. **Color-Coded Line**: Cyan line showing slip angle trace

### Default Configuration

- **Hotkey**: `Ctrl+5` - Toggle overlay on/off
- **Size**: 400x150 pixels (resizable with Alt+J)
- **Range**: ±20 degrees
- **Line Color**: Cyan/light blue (#33CCFF)
- **Warning Threshold**: 70% of max range (±14°)

## Configuration Options

Edit `config.json` after the overlay is created (drive once first):

```json
"OverlaySlipAngle": {
    "enabled": true,
    "toggle_hotkey": "ctrl-5",

    // Visual appearance
    "line_thickness": 2.0,
    "slip_angle_col": [0.2, 0.8, 1.0, 0.9],    // RGBA: cyan
    "centerline_col": [0.5, 0.5, 0.5, 0.4],    // RGBA: gray
    "warning_zone_col": [0.8, 0.2, 0.1, 0.15], // RGBA: red
    "text_col": [1.0, 1.0, 1.0, 1.0],          // RGBA: white

    // Behavior
    "max_angle_deg": 20.0,          // Y-axis range (±degrees)
    "warning_threshold": 0.7,        // 0-1, fraction of range
    "show_warning_zones": true,      // Show red warning zones
    "show_current_value": true       // Show numeric value in corner
}
```

### Color Format
Colors are RGBA arrays with values 0-1:
- `[R, G, B, A]` where A is alpha/transparency
- Example: `[1.0, 0.0, 0.0, 0.8]` = red at 80% opacity

## How It Works

### Calculation

The overlay calculates slip angle from velocity components:

```
vx = forward velocity (m/s)
vy = lateral velocity (m/s)

slip_angle = atan2(vy, vx)  // in radians
```

**Sign Convention:**
- Positive slip angle: Car sliding to the RIGHT (velocity vector points right of heading)
- Negative slip angle: Car sliding to the LEFT (velocity vector points left of heading)
- Zero slip angle: Car moving exactly in the direction it's pointing

### Data Source

Uses high-precision telemetry from iRacing SDK:
- `ir_VelocityX` - Forward velocity component (60 Hz)
- `ir_VelocityY` - Lateral velocity component (60 Hz)

**Note**: For even higher precision, the SDK provides 360 Hz versions (`ir_VelocityX_ST`, `ir_VelocityY_ST`) but the current implementation uses 60 Hz data which is sufficient for visualization.

## Usage Tips

### Understanding the Display

1. **Flat line at center**: Perfect grip, no sliding
2. **Line moves up**: Sliding left (counterclockwise rotation)
3. **Line moves down**: Sliding right (clockwise rotation)
4. **Entering warning zones**: Approaching limit of adhesion

### Practical Applications

**Learning Corner Entry:**
- Smooth increase in slip angle = good technique
- Sudden spike = too aggressive, locked wheels, or hitting a bump

**Practicing Consistency:**
- Aim for similar slip angle traces on consecutive laps
- Smooth curves indicate good car control

**Diagnosing Oversteer/Understeer:**
- Excessive slip angle in corners = oversteer tendency
- Zero slip angle but slow lap times = understeer (front wheels at limit)

**Trail Braking:**
- Watch slip angle increase as you release brake and turn in
- Spiky graph = unsmooth brake release

### Adjusting the Range

If the graph hits the top/bottom limits frequently:
- Increase `max_angle_deg` (try 30 or 40)

If the line stays too close to center:
- Decrease `max_angle_deg` (try 10 or 15)

For drifting or loose surfaces:
- Try 45-60 degrees

## Building

The overlay is automatically included when building the project:

```bash
msbuild iron.sln /p:Configuration=Release /p:Platform=x64
```

Files added:
- `OverlaySlipAngle.h` - Header-only overlay implementation
- Modified: `main.cpp` - Integration and hotkey handling
- Modified: `iron.vcxproj` - Visual Studio project file

## Technical Details

### Implementation

- **Type**: Header-only class inheriting from `Overlay`
- **Update Rate**: 60 Hz (matches iRacing telemetry rate)
- **Data Storage**: `std::vector<float2>` for vertex positions
- **Rendering**: Direct2D path geometry for smooth lines
- **Memory**: Minimal - one float2 per horizontal pixel

### Performance

- Negligible CPU impact (simple atan2 calculation)
- Minimal GPU usage (single path geometry per frame)
- No heap allocations during runtime (after initial resize)

## Future Enhancements

Possible improvements:
- Show steering angle overlay for comparison
- Add yaw rate indicator
- Display lateral G-force alongside slip angle
- Show front/rear slip angle separately (requires wheel position data)
- Peak hold indicators
- Configurable averaging/smoothing

## Troubleshooting

**Overlay not appearing:**
- Press `Ctrl+5` to toggle it on
- Check you're in the car (not in menus/garage)
- Verify `enabled: true` in config.json

**Values seem wrong:**
- Slip angle is calculated from velocity, not GPS position
- Very low speeds (<5 m/s) may show noisy values due to numerical precision
- Stationary car will show undefined slip angle

**Line is flat:**
- Make sure you're moving and cornering
- Check that iRacing is actually running
- Try increasing sensitivity by reducing `max_angle_deg`

**Graph updating slowly:**
- Default is 60 Hz, can't go faster without using `_ST` high-frequency data
- Check if performance_mode_30hz is enabled in General settings
