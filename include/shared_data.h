// Author: David
// Module: Shared Memory Contract
#pragma once
#include <cstdint>

#define SHM_ODOM_NAME     "/odom"
#define SHM_GOAL_NAME     "/goal"
#define SHM_MANUAL_NAME   "/manual"
#define SHM_CMDSTAT_NAME  "/cmdstat"
#define SEM_ODOM_NAME     "/odom_sem"
#define SEM_GOAL_NAME     "/goal_sem"
#define SEM_MANUAL_NAME   "/manual_sem"
#define SEM_CMDSTAT_NAME  "/cmdstat_sem"
#define SHM_FORMAT_VERSION 1u


// Odometry data struct
// Author: Severin
struct Pose
{
    double position[3] = {0,0,0};
    double orientation[4] = {0,0,0,0};
};

struct Twist
{
    double linear[3] = {0,0,0};
    double angular[3] = {0,0,0};
};

struct OdomData
{
    Pose pose;
    Twist twist;
    char frame_id[32] = "odom";

    bool active = 0; // Connection status
    uint64_t timestamp = 0; // Last active message timestamp
    uint64_t sequence_counter = 0; // Total number of processed messages
};

// Scan Data struct
// Author: Clara
struct ScanData
{
    uint32_t seq = 0;

    double angle_min = 0.0;
    double angle_max = 0.0;
    double angle_increment = 0.0;

    double range_min = 0.0;
    double range_max = 0.0;

    double ranges[360] = {};
    double intensities[360] = {};

    int count = 0;

    char frame_id[32] = {};
};

//Goal Pose
struct GoalPose
{
    double position[2] = {0,0};// x, y
    double orientation[1] = {0}; // only yaw is used
    uint8_t Goal_enable = 0; // 0 = invalid, 1 = valid werden daten geschrieben
    uint8_t Manual_enable = 0; // 0 = disable, 1 = enable manual control

};

struct ManualControl
{
    double Manual_linear_x = 0; 
    double Manual_angular_z = 0;
};


