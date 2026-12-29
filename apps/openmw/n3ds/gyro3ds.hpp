#ifndef OPENMW_APPS_OPENMW_N3DS_GYRO3DS_H
#define OPENMW_APPS_OPENMW_N3DS_GYRO3DS_H

#include <array>

// Aiming by tilting the console (Options > Visuals, [Input] gyro aim). The gyroscope is read through libctru, not SDL:
// SDL 2's 3DS sensor driver keeps the gyroscope and the accelerometer powered from SDL_Init to SDL_Quit, and reports
// raw counts where SDL promises radians per second.
namespace omw3ds
{
    // [Input] gyro aim
    enum GyroAimMode
    {
        GyroAim_Off = 0,
        GyroAim_Always = 1,
        GyroAim_Drawn = 2, // a weapon (fists too) or magic is ready
        GyroAim_Ranged = 3, // a bow, crossbow or thrown weapon is ready, or a spell cast on touch or on a target
    };

    // Once per frame while the mode isn't Off, in menus too (it learns the sensor's resting offset there): the turn
    // rates since the last call in radians per second, times the sensitivity. Powers the gyroscope when it isn't yet,
    // or no longer after the HOME Menu or sleep. In the order that suits OpenMW's default axes (-x turns, y tilts).
    std::array<float, 3> readGyro();

    // Whether the console's movement may turn the view now: playing, not paused, looking allowed, and what the mode
    // asks for in the player's hands.
    bool gyroAimAllowed();

    // Powers the gyroscope down: the mode was set to Off, or the game exits.
    void stopGyro();
}

#endif
