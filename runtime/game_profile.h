// Target game constants for Yoshi's Crafted World (Nintendo Switch, UE 4.18.3, NintendoSDK 4.4.1, update 1.0.1 / v65536).
#pragma once

#define CRAFTED_GAME_NAME "yoshi"
#define CRAFTED_GAME_TITLE "Yoshi's Crafted World"
#define CRAFTED_APPLICATION_ID 0x01006000040C2000ull
// main.npdm META (identical in base v0 and update v65536): priority 44, core 0, 128 KiB stack.
#define CRAFTED_MAIN_FROM_NPDM 0
#define CRAFTED_MAIN_PRIO 44
#define CRAFTED_MAIN_CORE 0
#define CRAFTED_MAIN_STACK 0x20000u
// UE4 4.18.3 FViewUniformShaderParameters (runtime/vk_scene.c): 2848 bytes, WorldToClip at float 16, ViewToClip at
// float 96, ViewSizeAndInvSize at float 472 (measured in Villa Locomotora).
#define CRAFTED_VIEW_UB_SIZE 2848u
#define CRAFTED_VIEW_WORLD_TO_CLIP 16
#define CRAFTED_VIEW_VIEW_TO_CLIP 96
#define CRAFTED_VIEW_SIZE_OFFSET 472u
// Native gameplay frame rate (runtime/frame_rate.c): 60 fps (30 on screens with present interval 2).
#define CRAFTED_NATIVE_HZ 60
// Internal 3D view height at docked 1080p (1268x716 inside a 1584x892 buffer): 100% scene scale matches window height.
#define CRAFTED_SCENE_HEIGHT 716.0f
#define CRAFTED_SCENE_BASE (1080.0f / CRAFTED_SCENE_HEIGHT)
