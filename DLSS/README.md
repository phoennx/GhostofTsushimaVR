# GoTVR launcher runtimes

Choose **DLSS runtime override** in Graphics. VR launch installs the selected Super Resolution runtime. The launcher checks the file hash, saves the original and leaves unknown custom files alone. Off, flat launch and uninstall restore the saved DLL. The choice does not change upscaling quality or frame generation.

- **Latest** uses [NVIDIA 310.9.1](https://github.com/NVIDIA/DLSS/tree/v310.9.1) by default. [License](NVIDIA-LICENSE.txt)
- **Legacy** uses [NVIDIA 3.7.0](https://github.com/NVIDIA/DLSS/tree/v3.7.0). This SDK production build has the game's original version number. Select Off for the exact file the player started with. [License](legacy/NVIDIA-LICENSE.txt)

The launcher includes both components for use with GoTVR under the respective NVIDIA licenses. They are excluded from any open-source license covering the mod. NVIDIA DLSS and associated marks belong to NVIDIA Corporation.
