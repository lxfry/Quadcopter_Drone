# Xbox Controller Functional Test

![Xbox Controller Tester showing the connected controller and its input layout](docs/images/XBOX_Controller_Tester.png)

To check that my Xbox controller was working properly, I connected it to a Windows PC over USB and tested its buttons, triggers, and thumbsticks. I ran the test on November 6, 2026, in Chrome 157 using a free browser-based tool. [deformed.gg Xbox Controller Tester](https://deformed.gg/xbox-controller-tester/)

## Procedure

1. Connect the controller over USB, open the tester, and press a button so the browser detects it.
2. Press each button and both stick clicks to check the mapping. Squeeze and release each trigger through its full travel.
3. Leave both sticks untouched for the rest test, then rotate each stick around its full range.
4. Run the vibration check and confirm that the controller rumbles.

## Results

Chrome reported the device as `Xbox 360 Controller (XInput STANDARD GAMEPAD)`. The results reflect the inputs Chrome received through Windows.

| Check | Result |
| --- | --- |
| Button coverage and mapping | All 17 inputs in the browser's standard button layout registered and matched their expected positions. |
| Left and right triggers | Both covered the full normalized range from 0 to 1.00. |
| Left stick at rest | Steady 3.1% offset toward the upper right, with 0% measured wander. The tester suggested a 6% deadzone. |
| Right stick at rest | Steady 1.2% offset, with 0% measured wander. |
| Left stick range | Covered all 36 directions, with normalized reach from 1.009 to 1.146. |
| Right stick range | Covered all 36 directions, with normalized reach from 1.014 to 1.216. |
| Vibration | The tester sent a rumble command, and I felt the controller vibrate. |

## Test records

- [Plain-text summary](Summary.txt)
- [JSON results with per-direction stick measurements](controller-test-2026-11-06-18-46.json)
- [Project report, Section 3.1, Controller Check](../../../Report/LateX/main.tex#L548)
