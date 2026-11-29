#include "raylib.h"
#include "raymath.h"
#include "sounds.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#define SCREEN_W 1024
#define SCREEN_H 600

#define MAX_BALLS 120
#define MAX_LINE_SEGS 400
#define MAX_BUMPERS 16
#define MAX_TRIANGLES 16
#define MAX_VORTICES 6
#define MAX_PARTICLES 250

typedef enum {
    GAME_MODE_FREE_SPACE = 0,
    GAME_MODE_PINBALL,
    GAME_MODE_COUNT
} GameMode;

typedef enum {
    TOOL_SPAWN_BALL = 0,
    TOOL_DRAW_RAMP,
    TOOL_PLACE_BUMPER,
    TOOL_PLACE_TRIANGLE,
    TOOL_PLACE_VORTEX,
    TOOL_POP_BALL,
    TOOL_COUNT
} ToolMode;

typedef enum {
    BALL_RUBBER = 0,
    BALL_BOWLING,
    BALL_BUBBLE,
    BALL_NEON,
    BALL_PINBALL,
    BALL_TYPE_COUNT
} BallType;

typedef enum {
    GRAV_EARTH = 0,
    GRAV_MOON,
    GRAV_ZERO,
    GRAV_REVERSE,
    GRAV_COUNT
} GravityMode;

typedef struct {
    Vector2 pos;
    Vector2 vel;
    float radius;
    float mass;
    float restitution;
    BallType type;
    Color color;
    bool active;
    float life;
} Ball;

typedef struct {
    Vector2 a;
    Vector2 b;
    Color color;
    float thickness;
    bool active;
} LineSegment;

typedef struct {
    Vector2 pos;
    float baseRadius;
    float currentRadius;
    float flashTimer;
    Color color;
    bool active;
} Bumper;

typedef struct {
    Vector2 p1;
    Vector2 p2;
    Vector2 p3;
    float flashTimer;
    Color color;
    bool active;
} TriangleBouncer;

typedef struct {
    Vector2 pos;
    float radius;
    float spinAngle;
    Color color;
    bool active;
} Vortex;

typedef struct {
    Vector2 pos;
    Vector2 vel;
    Color color;
    float size;
    float life;
    float maxLife;
    bool active;
} Particle;

// --- Global Game State ---
static GameMode g_gameMode = GAME_MODE_FREE_SPACE;
static Ball g_balls[MAX_BALLS];
static LineSegment g_lines[MAX_LINE_SEGS];
static int g_lineCount = 0;
static Bumper g_bumpers[MAX_BUMPERS];
static TriangleBouncer g_triangles[MAX_TRIANGLES];
static Vortex g_vortices[MAX_VORTICES];
static Particle g_particles[MAX_PARTICLES];

static ToolMode g_tool = TOOL_SPAWN_BALL;
static BallType g_currentBallType = BALL_RUBBER;
static GravityMode g_gravityMode = GRAV_EARTH;

static Vector2 g_lastDrawPos = { -1, -1 };
static bool g_isDrawing = false;
static float g_clearFlashTimer = 0.0f;
static Vector2 g_activeInputPos = { -1, -1 };
static bool g_hasActiveTouch = false;

// --- Sound & Button Debouncing (Rate Limiting) ---
typedef enum {
    SND_BOUNCE = 0,
    SND_THUD,
    SND_CHIME,
    SND_BUMPER,
    SND_POP,
    SND_PORTAL,
    SND_CLICK,
    SND_TYPE_COUNT
} SoundType;

static float g_soundCooldowns[SND_TYPE_COUNT] = { 0 };
static const float g_soundMinIntervals[SND_TYPE_COUNT] = {
    0.065f, // SND_BOUNCE: prevents rapid machine-gun sound when balls roll or cluster
    0.120f, // SND_THUD: heavy impact cooldown
    0.150f, // SND_CHIME
    0.080f, // SND_BUMPER
    0.050f, // SND_POP
    0.160f, // SND_PORTAL: prevents overlapping whoosh distortion
    0.100f  // SND_CLICK
};

static void PlaySoundDebounced(Sound sound, SoundType type) {
    if (g_soundCooldowns[type] <= 0.0f) {
        PlaySound(sound);
        g_soundCooldowns[type] = g_soundMinIntervals[type];
    }
}

// Button Debounce & Hold Latch
static float g_buttonCooldown = 0.0f;
static bool g_buttonWasHeld = false;

// --- Helper Functions ---
static float FloatRand(float min, float max) {
    return min + (float)rand() / ((float)RAND_MAX / (max - min));
}

static void SpawnParticle(Vector2 pos, Vector2 vel, Color col, float size, float life) {
    for (int i = 0; i < MAX_PARTICLES; i++) {
        if (!g_particles[i].active) {
            g_particles[i].pos = pos;
            g_particles[i].vel = vel;
            g_particles[i].color = col;
            g_particles[i].size = size;
            g_particles[i].life = life;
            g_particles[i].maxLife = life;
            g_particles[i].active = true;
            return;
        }
    }
}

static void BurstConfetti(Vector2 pos, int count) {
    Color colors[] = { RED, ORANGE, YELLOW, GREEN, SKYBLUE, PURPLE, PINK, GOLD };
    int numColors = sizeof(colors) / sizeof(colors[0]);
    for (int i = 0; i < count; i++) {
        float angle = FloatRand(0, 2.0f * PI);
        float speed = FloatRand(60.0f, 320.0f);
        Vector2 vel = { cosf(angle) * speed, sinf(angle) * speed };
        Color col = colors[rand() % numColors];
        SpawnParticle(pos, vel, col, FloatRand(5.0f, 10.0f), FloatRand(0.6f, 1.4f));
    }
}

static void SpawnBall(Vector2 pos, Vector2 vel, BallType type) {
    int freeIdx = -1;
    for (int i = 0; i < MAX_BALLS; i++) {
        if (!g_balls[i].active) {
            freeIdx = i;
            break;
        }
    }
    if (freeIdx == -1) freeIdx = rand() % MAX_BALLS;

    Ball *b = &g_balls[freeIdx];
    b->pos = pos;
    b->vel = vel;
    b->type = type;
    b->active = true;
    b->life = 0.0f;

    switch (type) {
        case BALL_RUBBER:
            b->radius = FloatRand(20.0f, 26.0f);
            b->mass = 1.0f;
            b->restitution = 0.85f;
            b->color = (Color){ 245, 75, 75, 255 }; // Bright punchy red
            break;
        case BALL_BOWLING:
            b->radius = FloatRand(32.0f, 38.0f);
            b->mass = 5.0f;
            b->restitution = 0.28f;
            b->color = (Color){ 65, 55, 95, 255 }; // Dark heavy indigo
            break;
        case BALL_BUBBLE:
            b->radius = FloatRand(24.0f, 30.0f);
            b->mass = 0.25f;
            b->restitution = 0.92f;
            b->color = (Color){ 100, 215, 255, 210 }; // Translucent cyan
            break;
        case BALL_NEON:
            b->radius = FloatRand(16.0f, 20.0f);
            b->mass = 0.7f;
            b->restitution = 0.98f;
            b->color = (Color){ 80, 255, 120, 255 }; // Electric neon green
            break;
        case BALL_PINBALL:
            b->radius = 16.0f;
            b->mass = 2.2f;
            b->restitution = 0.94f;
            b->color = (Color){ 230, 240, 250, 255 }; // Polished chrome steel
            break;
        default:
            break;
    }

    PlaySoundDebounced(g_sounds.bounce, SND_BOUNCE);
    BurstConfetti(pos, 8);
}

static void AddLineSegment(Vector2 a, Vector2 b) {
    if (g_lineCount >= MAX_LINE_SEGS) {
        for (int i = 0; i < MAX_LINE_SEGS - 1; i++) {
            g_lines[i] = g_lines[i + 1];
        }
        g_lineCount = MAX_LINE_SEGS - 1;
    }
    g_lines[g_lineCount].a = a;
    g_lines[g_lineCount].b = b;
    g_lines[g_lineCount].thickness = 8.0f;
    g_lines[g_lineCount].color = (g_gameMode == GAME_MODE_PINBALL) ? (Color){ 255, 120, 40, 255 } : (Color){ 255, 195, 30, 255 };
    g_lines[g_lineCount].active = true;
    g_lineCount++;
}

static void PlaceBumper(Vector2 pos) {
    for (int i = 0; i < MAX_BUMPERS; i++) {
        if (!g_bumpers[i].active) {
            g_bumpers[i].pos = pos;
            g_bumpers[i].baseRadius = 32.0f;
            g_bumpers[i].currentRadius = 32.0f;
            g_bumpers[i].flashTimer = 0.0f;
            g_bumpers[i].color = (g_gameMode == GAME_MODE_PINBALL) ? (Color){ 255, 60, 100, 255 } : (Color){ 255, 105, 180, 255 };
            g_bumpers[i].active = true;
            PlaySoundDebounced(g_sounds.bumper, SND_BUMPER);
            BurstConfetti(pos, 15);
            return;
        }
    }
}

static void PlaceTriangleBouncer(Vector2 p1, Vector2 p2, Vector2 p3) {
    for (int i = 0; i < MAX_TRIANGLES; i++) {
        if (!g_triangles[i].active) {
            g_triangles[i].p1 = p1;
            g_triangles[i].p2 = p2;
            g_triangles[i].p3 = p3;
            g_triangles[i].flashTimer = 0.0f;
            g_triangles[i].color = (Color){ 255, 180, 30, 255 };
            g_triangles[i].active = true;
            PlaySoundDebounced(g_sounds.bumper, SND_BUMPER);
            Vector2 center = { (p1.x + p2.x + p3.x) / 3.0f, (p1.y + p2.y + p3.y) / 3.0f };
            BurstConfetti(center, 12);
            return;
        }
    }
}

static void PlaceTriangleAtPoint(Vector2 pos) {
    // Generate an angled slingshot triangle centered around the tap point
    float w = 70.0f;
    float h = 90.0f;
    Vector2 p1, p2, p3;

    if (pos.x < SCREEN_W / 2.0f) {
        // Angled to kick balls to the right
        p1 = (Vector2){ pos.x - 20.0f, pos.y - h * 0.5f };
        p2 = (Vector2){ pos.x + w - 20.0f, pos.y + h * 0.5f };
        p3 = (Vector2){ pos.x - 20.0f, pos.y + h * 0.5f };
    } else {
        // Angled to kick balls to the left
        p1 = (Vector2){ pos.x + 20.0f, pos.y - h * 0.5f };
        p2 = (Vector2){ pos.x + 20.0f, pos.y + h * 0.5f };
        p3 = (Vector2){ pos.x - w + 20.0f, pos.y + h * 0.5f };
    }
    PlaceTriangleBouncer(p1, p2, p3);
}

static void PlaceVortex(Vector2 pos) {
    // Vortices only allowed in Free Space mode
    if (g_gameMode != GAME_MODE_FREE_SPACE) return;

    for (int i = 0; i < MAX_VORTICES; i++) {
        if (!g_vortices[i].active) {
            g_vortices[i].pos = pos;
            g_vortices[i].radius = 70.0f;
            g_vortices[i].spinAngle = 0.0f;
            g_vortices[i].color = (Color){ 140, 80, 255, 255 };
            g_vortices[i].active = true;
            PlaySoundDebounced(g_sounds.portal, SND_PORTAL);
            BurstConfetti(pos, 20);
            return;
        }
    }
}

static void ClearCanvas(void) {
    for (int i = 0; i < MAX_BALLS; i++) g_balls[i].active = false;
    for (int i = 0; i < MAX_BUMPERS; i++) g_bumpers[i].active = false;
    for (int i = 0; i < MAX_TRIANGLES; i++) g_triangles[i].active = false;
    for (int i = 0; i < MAX_VORTICES; i++) g_vortices[i].active = false;
    g_lineCount = 0;
    g_clearFlashTimer = 0.35f;
    PlaySoundDebounced(g_sounds.pop, SND_POP);
    BurstConfetti((Vector2){ SCREEN_W / 2.0f, SCREEN_H / 2.0f }, 60);
}

// Pre-seeded classic Pinball Arcade Layout
static void SetupPinballTable(void) {
    ClearCanvas();
    g_gravityMode = GRAV_EARTH; // Locked Earth gravity
    g_currentBallType = BALL_PINBALL;

    // Outer guide ramps
    AddLineSegment((Vector2){ 70, 100 }, (Vector2){ 70, 430 });
    AddLineSegment((Vector2){ 70, 430 }, (Vector2){ 250, 560 });

    // Right plunger lane & guide
    AddLineSegment((Vector2){ 950, 100 }, (Vector2){ 950, 560 });
    AddLineSegment((Vector2){ 875, 140 }, (Vector2){ 875, 560 }); // Plunger lane separator
    AddLineSegment((Vector2){ 875, 430 }, (Vector2){ 770, 560 });

    // Top arch
    AddLineSegment((Vector2){ 70, 100 }, (Vector2){ 200, 70 });
    AddLineSegment((Vector2){ 200, 70 }, (Vector2){ 830, 70 });
    AddLineSegment((Vector2){ 830, 70 }, (Vector2){ 950, 100 });

    // 3 Pop Bumpers in triangle formation (Top Center)
    PlaceBumper((Vector2){ 450, 200 });
    PlaceBumper((Vector2){ 570, 200 });
    PlaceBumper((Vector2){ 510, 300 });

    // 2 Classic Pinball Slingshots (Triangle Bouncers) near flipper area
    // Left Slingshot
    PlaceTriangleBouncer((Vector2){ 240, 420 }, (Vector2){ 325, 510 }, (Vector2){ 240, 510 });
    // Right Slingshot
    PlaceTriangleBouncer((Vector2){ 780, 420 }, (Vector2){ 780, 510 }, (Vector2){ 695, 510 });

    // Center deflection diamond
    AddLineSegment((Vector2){ 450, 420 }, (Vector2){ 510, 450 });
    AddLineSegment((Vector2){ 510, 450 }, (Vector2){ 570, 420 });

    // Plunge 1 starting shiny pinball
    SpawnBall((Vector2){ 912, 530 }, (Vector2){ 0, -750 }, BALL_PINBALL);
}

// --- Physics Helper: Test Circle vs Segment Collision ---
static bool CheckCircleSegmentBounce(Ball *b, Vector2 segA, Vector2 segB, float thickness, float restitution, float impulseMultiplier, bool isSlingshot) {
    Vector2 ab = Vector2Subtract(segB, segA);
    float abLenSq = ab.x * ab.x + ab.y * ab.y;
    if (abLenSq < 0.001f) return false;

    Vector2 ap = Vector2Subtract(b->pos, segA);
    float t = (ap.x * ab.x + ap.y * ab.y) / abLenSq;
    if (t < 0.0f) t = 0.0f;
    else if (t > 1.0f) t = 1.0f;

    Vector2 closest = { segA.x + t * ab.x, segA.y + t * ab.y };
    Vector2 toBall = Vector2Subtract(b->pos, closest);
    float dist = Vector2Length(toBall);
    float totalR = b->radius + (thickness * 0.5f);

    if (dist < totalR) {
        Vector2 normal = (dist > 0.001f) ? Vector2Scale(toBall, 1.0f / dist) : (Vector2){ 0.0f, -1.0f };
        b->pos = Vector2Add(closest, Vector2Scale(normal, totalR + 0.5f));

        float vNorm = Vector2DotProduct(b->vel, normal);
        if (vNorm < 0.0f) {
            Vector2 vNormalVec = Vector2Scale(normal, vNorm);
            Vector2 vTangentVec = Vector2Subtract(b->vel, vNormalVec);

            if (isSlingshot) {
                // High-energy pinball slingshot kick!
                float currentSpeed = Vector2Length(b->vel);
                float launchSpeed = (currentSpeed < 380.0f) ? 520.0f : currentSpeed * impulseMultiplier;
                if (launchSpeed > 950.0f) launchSpeed = 950.0f;
                b->vel = Vector2Scale(normal, launchSpeed);
            } else {
                b->vel = Vector2Subtract(Vector2Scale(vTangentVec, 0.97f), Vector2Scale(vNormalVec, restitution));
            }
            return true;
        }
    }
    return false;
}

// --- Physics Update ---
static void UpdatePhysics(float dt) {
    // Update Sound Debounce Cooldown Timers
    for (int s = 0; s < SND_TYPE_COUNT; s++) {
        if (g_soundCooldowns[s] > 0.0f) {
            g_soundCooldowns[s] -= dt;
            if (g_soundCooldowns[s] < 0.0f) g_soundCooldowns[s] = 0.0f;
        }
    }

    // Update Button Debounce Cooldown
    if (g_buttonCooldown > 0.0f) {
        g_buttonCooldown -= dt;
        if (g_buttonCooldown < 0.0f) g_buttonCooldown = 0.0f;
    }

    // Determine gravity vector
    Vector2 gravity = { 0.0f, 0.0f };
    if (g_gameMode == GAME_MODE_PINBALL) {
        // Pinball gravity is permanently active downwards!
        gravity = (Vector2){ 0.0f, 750.0f };
    } else {
        switch (g_gravityMode) {
            case GRAV_EARTH:   gravity = (Vector2){ 0.0f, 650.0f }; break;
            case GRAV_MOON:    gravity = (Vector2){ 0.0f, 180.0f }; break;
            case GRAV_ZERO:    gravity = (Vector2){ 0.0f, 0.0f };   break;
            case GRAV_REVERSE: gravity = (Vector2){ 0.0f, -450.0f }; break;
            default: break;
        }
    }

    // 1. Update Bumpers
    for (int i = 0; i < MAX_BUMPERS; i++) {
        if (!g_bumpers[i].active) continue;
        if (g_bumpers[i].flashTimer > 0.0f) {
            g_bumpers[i].flashTimer -= dt;
            if (g_bumpers[i].flashTimer < 0.0f) g_bumpers[i].flashTimer = 0.0f;
        }
        g_bumpers[i].currentRadius += (g_bumpers[i].baseRadius - g_bumpers[i].currentRadius) * 12.0f * dt;
    }

    // 2. Update Triangle Slingshots
    for (int i = 0; i < MAX_TRIANGLES; i++) {
        if (!g_triangles[i].active) continue;
        if (g_triangles[i].flashTimer > 0.0f) {
            g_triangles[i].flashTimer -= dt;
            if (g_triangles[i].flashTimer < 0.0f) g_triangles[i].flashTimer = 0.0f;
        }
    }

    // 3. Update Vortices (Free Space only)
    if (g_gameMode == GAME_MODE_FREE_SPACE) {
        for (int i = 0; i < MAX_VORTICES; i++) {
            if (!g_vortices[i].active) continue;
            g_vortices[i].spinAngle += 3.5f * dt;
            if (g_vortices[i].spinAngle > 2.0f * PI) g_vortices[i].spinAngle -= 2.0f * PI;
        }
    }

    // 4. Update Balls
    for (int i = 0; i < MAX_BALLS; i++) {
        if (!g_balls[i].active) continue;
        Ball *b = &g_balls[i];
        b->life += dt;

        Vector2 effGravity = gravity;
        if (b->type == BALL_BUBBLE && g_gameMode == GAME_MODE_FREE_SPACE) {
            effGravity.y = -120.0f + sinf(b->life * 4.0f) * 30.0f;
            effGravity.x += cosf(b->life * 3.0f) * 40.0f;
        }

        b->vel.x += effGravity.x * dt;
        b->vel.y += effGravity.y * dt;

        // Vortex attraction (Free Space only)
        if (g_gameMode == GAME_MODE_FREE_SPACE) {
            for (int v = 0; v < MAX_VORTICES; v++) {
                if (!g_vortices[v].active) continue;
                Vector2 toVortex = Vector2Subtract(g_vortices[v].pos, b->pos);
                float dist = Vector2Length(toVortex);
                if (dist > 5.0f && dist < 220.0f) {
                    Vector2 dir = Vector2Scale(toVortex, 1.0f / dist);
                    float pullForce = 850.0f * (1.0f - dist / 220.0f);
                    Vector2 tangent = { -dir.y, dir.x };
                    b->vel.x += (dir.x * pullForce + tangent.x * pullForce * 1.2f) * dt;
                    b->vel.y += (dir.y * pullForce + tangent.y * pullForce * 1.2f) * dt;

                    if (dist < 18.0f) {
                        float launchAngle = FloatRand(0, 2.0f * PI);
                        b->vel = (Vector2){ cosf(launchAngle) * 550.0f, sinf(launchAngle) * 550.0f };
                        PlaySoundDebounced(g_sounds.portal, SND_PORTAL);
                        BurstConfetti(g_vortices[v].pos, 12);
                    }
                }
            }
        }

        // Air damping
        float damping = (b->type == BALL_BUBBLE) ? 0.975f : 0.997f;
        b->vel.x *= damping;
        b->vel.y *= damping;

        // Move
        b->pos.x += b->vel.x * dt;
        b->pos.y += b->vel.y * dt;

        // Sparkle trail for neon and pinball
        if ((b->type == BALL_NEON || b->type == BALL_PINBALL) && Vector2Length(b->vel) > 90.0f) {
            if (rand() % 3 == 0) {
                Color trailCol = (b->type == BALL_PINBALL) ? (Color){ 200, 230, 255, 200 } : b->color;
                SpawnParticle(b->pos, (Vector2){ FloatRand(-20, 20), FloatRand(-20, 20) }, trailCol, FloatRand(3, 5), 0.30f);
            }
        }

        // Screen Boundaries
        float topLimit = 64.0f + b->radius;
        float bottomLimit = (float)SCREEN_H - b->radius;
        float leftLimit = b->radius;
        float rightLimit = (float)SCREEN_W - b->radius;

        if (b->pos.x < leftLimit) {
            b->pos.x = leftLimit;
            b->vel.x = -b->vel.x * b->restitution;
            if (fabsf(b->vel.x) > 40.0f) PlaySoundDebounced(g_sounds.bounce, SND_BOUNCE);
        } else if (b->pos.x > rightLimit) {
            b->pos.x = rightLimit;
            b->vel.x = -b->vel.x * b->restitution;
            if (fabsf(b->vel.x) > 40.0f) PlaySoundDebounced(g_sounds.bounce, SND_BOUNCE);
        }

        if (b->pos.y < topLimit) {
            b->pos.y = topLimit;
            b->vel.y = -b->vel.y * b->restitution;
            if (fabsf(b->vel.y) > 40.0f) PlaySoundDebounced(g_sounds.bounce, SND_BOUNCE);
        } else if (b->pos.y > bottomLimit) {
            b->pos.y = bottomLimit;
            b->vel.y = -b->vel.y * b->restitution;
            b->vel.x *= 0.94f;
            if (fabsf(b->vel.y) > 50.0f) {
                if (b->type == BALL_BOWLING) PlaySoundDebounced(g_sounds.thud, SND_THUD);
                else PlaySoundDebounced(g_sounds.bounce, SND_BOUNCE);
            }
        }

        // Round Bumper collisions
        for (int j = 0; j < MAX_BUMPERS; j++) {
            if (!g_bumpers[j].active) continue;
            Vector2 delta = Vector2Subtract(b->pos, g_bumpers[j].pos);
            float dist = Vector2Length(delta);
            float minDist = b->radius + g_bumpers[j].currentRadius;
            if (dist < minDist && dist > 0.001f) {
                Vector2 normal = Vector2Scale(delta, 1.0f / dist);
                b->pos = Vector2Add(g_bumpers[j].pos, Vector2Scale(normal, minDist + 1.0f));

                float currentSpeed = Vector2Length(b->vel);
                float launchSpeed = (currentSpeed < 320.0f) ? 460.0f : currentSpeed * 1.35f;
                if (launchSpeed > 880.0f) launchSpeed = 880.0f;
                b->vel = Vector2Scale(normal, launchSpeed);

                g_bumpers[j].currentRadius = g_bumpers[j].baseRadius * 1.35f;
                g_bumpers[j].flashTimer = 0.25f;
                PlaySoundDebounced(g_sounds.bumper, SND_BUMPER);
                BurstConfetti(g_bumpers[j].pos, 10);
            }
        }

        // Triangle Slingshot Bouncers collision
        for (int t = 0; t < MAX_TRIANGLES; t++) {
            if (!g_triangles[t].active) continue;
            TriangleBouncer *tr = &g_triangles[t];
            bool hit = false;
            if (CheckCircleSegmentBounce(b, tr->p1, tr->p2, 10.0f, b->restitution, 1.45f, true)) hit = true;
            else if (CheckCircleSegmentBounce(b, tr->p2, tr->p3, 10.0f, b->restitution, 1.45f, true)) hit = true;
            else if (CheckCircleSegmentBounce(b, tr->p3, tr->p1, 10.0f, b->restitution, 1.45f, true)) hit = true;

            if (hit) {
                tr->flashTimer = 0.25f;
                PlaySoundDebounced(g_sounds.bumper, SND_BUMPER);
                BurstConfetti(b->pos, 12);
            }
        }

        // Drawn line ramp collisions
        for (int k = 0; k < g_lineCount; k++) {
            if (!g_lines[k].active) continue;
            if (CheckCircleSegmentBounce(b, g_lines[k].a, g_lines[k].b, g_lines[k].thickness, b->restitution, 1.0f, false)) {
                if (Vector2Length(b->vel) > 60.0f) {
                    PlaySoundDebounced(g_sounds.bounce, SND_BOUNCE);
                }
            }
        }
    }

    // 5. Ball-to-Ball Elastic Collisions
    for (int i = 0; i < MAX_BALLS; i++) {
        if (!g_balls[i].active) continue;
        for (int j = i + 1; j < MAX_BALLS; j++) {
            if (!g_balls[j].active) continue;

            Ball *b1 = &g_balls[i];
            Ball *b2 = &g_balls[j];

            Vector2 delta = Vector2Subtract(b2->pos, b1->pos);
            float dist = Vector2Length(delta);
            float minDist = b1->radius + b2->radius;

            if (dist < minDist && dist > 0.001f) {
                Vector2 normal = Vector2Scale(delta, 1.0f / dist);
                float overlap = minDist - dist;

                float totalMass = b1->mass + b2->mass;
                b1->pos = Vector2Subtract(b1->pos, Vector2Scale(normal, overlap * (b2->mass / totalMass)));
                b2->pos = Vector2Add(b2->pos, Vector2Scale(normal, overlap * (b1->mass / totalMass)));

                Vector2 relVel = Vector2Subtract(b1->vel, b2->vel);
                float velAlongNormal = Vector2DotProduct(relVel, normal);

                if (velAlongNormal > 0.0f) {
                    float e = (b1->restitution < b2->restitution) ? b1->restitution : b2->restitution;
                    float impulseMagnitude = -(1.0f + e) * velAlongNormal / (1.0f / b1->mass + 1.0f / b2->mass);
                    Vector2 impulse = Vector2Scale(normal, impulseMagnitude);

                    b1->vel = Vector2Add(b1->vel, Vector2Scale(impulse, 1.0f / b1->mass));
                    b2->vel = Vector2Subtract(b2->vel, Vector2Scale(impulse, 1.0f / b2->mass));

                    if (velAlongNormal > 70.0f) {
                        PlaySoundDebounced(g_sounds.bounce, SND_BOUNCE);
                    }
                }
            }
        }
    }

    // 6. Update Particles
    for (int i = 0; i < MAX_PARTICLES; i++) {
        if (!g_particles[i].active) continue;
        g_particles[i].life -= dt;
        if (g_particles[i].life <= 0.0f) {
            g_particles[i].active = false;
            continue;
        }
        g_particles[i].pos.x += g_particles[i].vel.x * dt;
        g_particles[i].pos.y += g_particles[i].vel.y * dt;
        g_particles[i].vel.y += 300.0f * dt;
    }

    if (g_clearFlashTimer > 0.0f) {
        g_clearFlashTimer -= dt;
        if (g_clearFlashTimer < 0.0f) g_clearFlashTimer = 0.0f;
    }
}

// --- UI & Touch Input Handling ---
static void HandleTouchInput(void) {
    Vector2 inputPos = { -1, -1 };
    bool isDown = false;
    bool isPressed = false;
    bool isReleased = false;

    // 1. Check Mouse / DRM Pointer Position
    Vector2 mousePos = GetMousePosition();
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
        inputPos = mousePos;
        isDown = true;
    }

    // 2. Check Touchscreen Points
    int touchCount = GetTouchPointCount();
    if (touchCount > 0) {
        Vector2 tp = GetTouchPosition(0);
        if (tp.x >= 0 && tp.x <= (float)SCREEN_W && tp.y >= 0 && tp.y <= (float)SCREEN_H) {
            inputPos = tp;
            isDown = true;
        }
    }

    // Fallback: If mouse button just pressed
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        inputPos = mousePos;
        isDown = true;
        isPressed = true;
    }

    // 3. Reliable Hardware Edge Detection (Works on ALL touchscreens and mice)
    static bool s_wasDownLast = false;
    if (isDown && !s_wasDownLast) {
        isPressed = true;
    }
    if (!isDown && s_wasDownLast) {
        isReleased = true;
    }
    s_wasDownLast = isDown;

    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        isReleased = true;
    }

    if (isReleased) {
        g_buttonWasHeld = false;
        g_hasActiveTouch = false;
    }

    if (isDown) {
        g_activeInputPos = inputPos;
        g_hasActiveTouch = true;
    } else if (!isReleased) {
        g_isDrawing = false;
        g_lastDrawPos = (Vector2){ -1, -1 };
        return;
    }

    // Check Top Bar Toolbar Buttons (Y < 60) with Debounce & Latch
    if (inputPos.y >= 0 && inputPos.y <= 60 && (isPressed || isDown)) {
        if (g_buttonCooldown <= 0.0f && !g_buttonWasHeld) {
            g_buttonCooldown = 0.28f; // 280ms debounce delay
            g_buttonWasHeld = true;
            PlaySoundDebounced(g_sounds.click, SND_CLICK);

            float btnWidth = (float)SCREEN_W / 7.0f;
            int btnIdx = (int)(inputPos.x / btnWidth);

            // Button 0 is ALWAYS the Mode Switch!
            if (btnIdx == 0) {
                if (g_gameMode == GAME_MODE_FREE_SPACE) {
                    g_gameMode = GAME_MODE_PINBALL;
                    SetupPinballTable();
                    g_tool = TOOL_SPAWN_BALL;
                } else {
                    g_gameMode = GAME_MODE_FREE_SPACE;
                    ClearCanvas();
                    g_currentBallType = BALL_RUBBER;
                    g_tool = TOOL_SPAWN_BALL;
                }
                return;
            }

            if (g_gameMode == GAME_MODE_FREE_SPACE) {
                // Free Space Mode Tools:
                // [0: MODE] [1: BALL] [2: DRAW] [3: BUMP] [4: VORTEX] [5: GRAV] [6: CLEAR]
                switch (btnIdx) {
                    case 1:
                        if (g_tool == TOOL_SPAWN_BALL) {
                            g_currentBallType = (g_currentBallType + 1) % 4; // Rubber, Bowling, Bubble, Neon
                        } else {
                            g_tool = TOOL_SPAWN_BALL;
                        }
                        break;
                    case 2:
                        g_tool = TOOL_DRAW_RAMP;
                        break;
                    case 3:
                        g_tool = TOOL_PLACE_BUMPER;
                        break;
                    case 4:
                        g_tool = TOOL_PLACE_VORTEX;
                        break;
                    case 5:
                        g_gravityMode = (g_gravityMode + 1) % GRAV_COUNT;
                        PlaySoundDebounced(g_sounds.portal, SND_PORTAL);
                        break;
                    case 6:
                        ClearCanvas();
                        break;
                    default:
                        break;
                }
            } else {
                // Pinball Mode Tools:
                // [0: MODE] [1: LAUNCH] [2: RAMP] [3: ROUND] [4: TRIANGLE] [5: POP] [6: RESET]
                // (No gravity change, no vortex!)
                switch (btnIdx) {
                    case 1: // Launch Shiny Pinball
                        g_tool = TOOL_SPAWN_BALL;
                        g_currentBallType = BALL_PINBALL;
                        // Plunge ball from right lane or center
                        SpawnBall((Vector2){ 912, 530 }, (Vector2){ 0, FloatRand(-720.0f, -840.0f) }, BALL_PINBALL);
                        break;
                    case 2: // Draw Ramp
                        g_tool = TOOL_DRAW_RAMP;
                        break;
                    case 3: // Round Bumper
                        g_tool = TOOL_PLACE_BUMPER;
                        break;
                    case 4: // Triangle Slingshot Bouncer
                        g_tool = TOOL_PLACE_TRIANGLE;
                        break;
                    case 5: // Pop Ball
                        g_tool = TOOL_POP_BALL;
                        break;
                    case 6: // Reset Table
                        SetupPinballTable();
                        break;
                    default:
                        break;
                }
            }
        }
        return;
    }

    // Handle In-Game Canvas Interactions (Y > 60)
    if (inputPos.y > 64) {
        switch (g_tool) {
            case TOOL_SPAWN_BALL:
                if (isPressed) {
                    Vector2 vel = { FloatRand(-60.0f, 60.0f), FloatRand(-120.0f, 20.0f) };
                    if (g_gameMode == GAME_MODE_PINBALL) {
                        vel.y = FloatRand(-300.0f, -500.0f);
                        SpawnBall(inputPos, vel, BALL_PINBALL);
                    } else {
                        SpawnBall(inputPos, vel, g_currentBallType);
                    }
                }
                break;

            case TOOL_DRAW_RAMP:
                if (isDown) {
                    if (g_lastDrawPos.x > 0 && g_lastDrawPos.y > 0) {
                        float dist = Vector2Distance(g_lastDrawPos, inputPos);
                        if (dist > 14.0f) {
                            AddLineSegment(g_lastDrawPos, inputPos);
                            g_lastDrawPos = inputPos;
                        }
                    } else {
                        g_lastDrawPos = inputPos;
                    }
                }
                if (isReleased) {
                    g_lastDrawPos = (Vector2){ -1, -1 };
                }
                break;

            case TOOL_PLACE_BUMPER:
                if (isPressed) {
                    PlaceBumper(inputPos);
                }
                break;

            case TOOL_PLACE_TRIANGLE:
                if (isPressed) {
                    PlaceTriangleAtPoint(inputPos);
                }
                break;

            case TOOL_PLACE_VORTEX:
                if (isPressed && g_gameMode == GAME_MODE_FREE_SPACE) {
                    PlaceVortex(inputPos);
                }
                break;

            case TOOL_POP_BALL:
                if (isDown) {
                    for (int i = 0; i < MAX_BALLS; i++) {
                        if (!g_balls[i].active) continue;
                        if (Vector2Distance(inputPos, g_balls[i].pos) <= g_balls[i].radius + 15.0f) {
                            BurstConfetti(g_balls[i].pos, 25);
                            PlaySoundDebounced(g_sounds.pop, SND_POP);
                            g_balls[i].active = false;
                            break;
                        }
                    }
                }
                break;

            default:
                break;
        }
    }
}

// --- Render Functions ---
static void DrawGame(void) {
    BeginDrawing();
    
    // Background theme based on mode
    Color bgColor = (g_gameMode == GAME_MODE_PINBALL) ? (Color){ 20, 14, 30, 255 } : (Color){ 18, 16, 36, 255 };
    if (g_clearFlashTimer > 0.0f) {
        bgColor = (Color){ 60, 40, 90, 255 };
    }
    ClearBackground(bgColor);

    // Subtle background grid or pinball lights
    if (g_gameMode == GAME_MODE_PINBALL) {
        // Pinball table guide arrows / arcade styling
        DrawLine(875, 140, 875, SCREEN_H, (Color){ 255, 140, 40, 80 });
        for (int gy = 120; gy < SCREEN_H; gy += 100) {
            DrawCircle(475, gy, 3, (Color){ 255, 200, 50, 40 });
            DrawCircle(545, gy, 3, (Color){ 255, 200, 50, 40 });
        }
    } else {
        // Space grid
        for (int gx = 64; gx < SCREEN_W; gx += 96) {
            DrawLine(gx, 64, gx, SCREEN_H, (Color){ 255, 255, 255, 12 });
        }
        for (int gy = 96; gy < SCREEN_H; gy += 96) {
            DrawLine(0, gy, SCREEN_W, gy, (Color){ 255, 255, 255, 12 });
        }
    }

    // 1. Draw Vortices (Free Space only)
    if (g_gameMode == GAME_MODE_FREE_SPACE) {
        for (int i = 0; i < MAX_VORTICES; i++) {
            if (!g_vortices[i].active) continue;
            Vortex *v = &g_vortices[i];
            DrawCircleGradient(v->pos, v->radius, (Color){ 140, 60, 255, 160 }, (Color){ 20, 10, 40, 0 });
            for (int a = 0; a < 4; a++) {
                float angle = v->spinAngle + ((float)a * PI * 0.5f);
                Vector2 p1 = { v->pos.x + cosf(angle) * 15.0f, v->pos.y + sinf(angle) * 15.0f };
                Vector2 p2 = { v->pos.x + cosf(angle + 1.2f) * (v->radius * 0.75f), v->pos.y + sinf(angle + 1.2f) * (v->radius * 0.75f) };
                DrawLineEx(p1, p2, 4.0f, (Color){ 200, 140, 255, 200 });
            }
            DrawCircle((int)v->pos.x, (int)v->pos.y, 14, (Color){ 10, 5, 20, 255 });
            DrawCircleLines((int)v->pos.x, (int)v->pos.y, 14, (Color){ 220, 180, 255, 255 });
        }
    }

    // 2. Draw Line Ramps
    for (int i = 0; i < g_lineCount; i++) {
        if (!g_lines[i].active) continue;
        Color glowCol = (g_gameMode == GAME_MODE_PINBALL) ? (Color){ 255, 100, 30, 80 } : (Color){ 255, 180, 20, 80 };
        DrawLineEx(g_lines[i].a, g_lines[i].b, g_lines[i].thickness + 4.0f, glowCol);
        DrawLineEx(g_lines[i].a, g_lines[i].b, g_lines[i].thickness, g_lines[i].color);
        DrawCircleV(g_lines[i].a, g_lines[i].thickness * 0.5f, g_lines[i].color);
        DrawCircleV(g_lines[i].b, g_lines[i].thickness * 0.5f, g_lines[i].color);
    }

    // 3. Draw Triangle Slingshot Bouncers
    for (int i = 0; i < MAX_TRIANGLES; i++) {
        if (!g_triangles[i].active) continue;
        TriangleBouncer *tr = &g_triangles[i];
        Color bodyCol = (tr->flashTimer > 0.0f) ? WHITE : tr->color;

        // Glowing body
        DrawTriangle(tr->p1, tr->p2, tr->p3, (Color){ bodyCol.r, bodyCol.g, bodyCol.b, 175 });
        DrawTriangleLines(tr->p1, tr->p2, tr->p3, (Color){ 255, 240, 120, 255 });

        // High-tension slingshot rubber band face
        DrawLineEx(tr->p1, tr->p2, 6.0f, (Color){ 255, 230, 60, 255 });

        // Corner bumper posts (classic pinball rubber posts)
        DrawCircleV(tr->p1, 5.0f, (Color){ 240, 60, 60, 255 });
        DrawCircleV(tr->p2, 5.0f, (Color){ 240, 60, 60, 255 });
        DrawCircleV(tr->p3, 5.0f, (Color){ 240, 60, 60, 255 });
    }

    // 4. Draw Round Bumpers
    for (int i = 0; i < MAX_BUMPERS; i++) {
        if (!g_bumpers[i].active) continue;
        Bumper *bp = &g_bumpers[i];
        Color ringColor = (bp->flashTimer > 0.0f) ? WHITE : bp->color;
        DrawCircleGradient(bp->pos, bp->currentRadius * 1.5f, (Color){ ringColor.r, ringColor.g, ringColor.b, 90 }, BLANK);
        DrawCircle((int)bp->pos.x, (int)bp->pos.y, bp->currentRadius, ringColor);
        DrawCircle((int)bp->pos.x, (int)bp->pos.y, bp->currentRadius * 0.6f, (Color){ 35, 20, 50, 255 });
        DrawCircle((int)bp->pos.x, (int)bp->pos.y, bp->currentRadius * 0.25f, ringColor);
    }

    // 5. Draw Balls
    for (int i = 0; i < MAX_BALLS; i++) {
        if (!g_balls[i].active) continue;
        Ball *b = &g_balls[i];

        if (b->type == BALL_PINBALL) {
            // High-gloss polished chrome steel pinball
            DrawCircleV(b->pos, b->radius, b->color);
            DrawCircleLines((int)b->pos.x, (int)b->pos.y, b->radius, (Color){ 130, 150, 175, 255 });
            DrawCircle((int)(b->pos.x - b->radius * 0.35f), (int)(b->pos.y - b->radius * 0.35f), b->radius * 0.35f, WHITE);
        } else if (b->type == BALL_BUBBLE) {
            DrawCircleV(b->pos, b->radius, b->color);
            DrawCircleLines((int)b->pos.x, (int)b->pos.y, b->radius, (Color){ 255, 255, 255, 220 });
            DrawCircle((int)(b->pos.x - b->radius * 0.35f), (int)(b->pos.y - b->radius * 0.35f), b->radius * 0.22f, (Color){ 255, 255, 255, 200 });
        } else if (b->type == BALL_BOWLING) {
            DrawCircleV(b->pos, b->radius, b->color);
            DrawCircleLines((int)b->pos.x, (int)b->pos.y, b->radius, (Color){ 120, 110, 160, 255 });
            DrawCircle((int)(b->pos.x - 5), (int)(b->pos.y - 7), 3, (Color){ 20, 15, 30, 255 });
            DrawCircle((int)(b->pos.x + 5), (int)(b->pos.y - 7), 3, (Color){ 20, 15, 30, 255 });
            DrawCircle((int)b->pos.x, (int)(b->pos.y + 4), 3, (Color){ 20, 15, 30, 255 });
        } else if (b->type == BALL_NEON) {
            DrawCircleGradient(b->pos, b->radius * 1.8f, (Color){ 80, 255, 120, 100 }, BLANK);
            DrawCircleV(b->pos, b->radius, b->color);
            DrawCircle((int)b->pos.x, (int)b->pos.y, b->radius * 0.5f, WHITE);
        } else {
            // Standard rubber ball
            DrawCircleV(b->pos, b->radius, b->color);
            DrawCircle((int)(b->pos.x - b->radius * 0.3f), (int)(b->pos.y - b->radius * 0.3f), b->radius * 0.28f, (Color){ 255, 255, 255, 130 });
        }
    }

    // 6. Draw Particles
    for (int i = 0; i < MAX_PARTICLES; i++) {
        if (!g_particles[i].active) continue;
        float alpha = g_particles[i].life / g_particles[i].maxLife;
        Color c = g_particles[i].color;
        c.a = (unsigned char)(alpha * 255.0f);
        DrawRectangle((int)g_particles[i].pos.x, (int)g_particles[i].pos.y, (int)g_particles[i].size, (int)g_particles[i].size, c);
    }

    // 7. Draw Top Action Toolbar (Mode-Aware)
    DrawRectangle(0, 0, SCREEN_W, 60, (Color){ 24, 22, 42, 250 });
    DrawLine(0, 60, SCREEN_W, 60, (Color){ 80, 75, 120, 255 });

    float btnW = (float)SCREEN_W / 7.0f;
    const char *ballNames[] = { "RUBBER", "HEAVY", "BUBBLE", "NEON", "CHROME" };
    const char *gravNames[] = { "EARTH", "MOON", "ZERO-G", "UPWARD" };

    for (int i = 0; i < 7; i++) {
        Rectangle btnRect = { (float)i * btnW + 4, 6, btnW - 8, 48 };
        bool isSelected = false;
        Color btnCol = (Color){ 55, 50, 85, 255 };

        if (i == 0) {
            // Mode Toggle Button (Distinct highlight)
            btnCol = (g_gameMode == GAME_MODE_PINBALL) ? (Color){ 220, 90, 30, 255 } : (Color){ 70, 60, 160, 255 };
        } else if (g_gameMode == GAME_MODE_FREE_SPACE) {
            if (i == 1 && g_tool == TOOL_SPAWN_BALL)   { isSelected = true; btnCol = (Color){ 220, 70, 70, 255 }; }
            if (i == 2 && g_tool == TOOL_DRAW_RAMP)    { isSelected = true; btnCol = (Color){ 230, 160, 30, 255 }; }
            if (i == 3 && g_tool == TOOL_PLACE_BUMPER) { isSelected = true; btnCol = (Color){ 230, 70, 160, 255 }; }
            if (i == 4 && g_tool == TOOL_PLACE_VORTEX) { isSelected = true; btnCol = (Color){ 130, 70, 230, 255 }; }
            if (i == 5)                                { btnCol = (Color){ 60, 120, 220, 255 }; }
            if (i == 6)                                { btnCol = (Color){ 100, 40, 50, 255 }; }
        } else {
            // Pinball Mode
            if (i == 1 && g_tool == TOOL_SPAWN_BALL)     { isSelected = true; btnCol = (Color){ 220, 70, 70, 255 }; }
            if (i == 2 && g_tool == TOOL_DRAW_RAMP)      { isSelected = true; btnCol = (Color){ 230, 160, 30, 255 }; }
            if (i == 3 && g_tool == TOOL_PLACE_BUMPER)   { isSelected = true; btnCol = (Color){ 230, 70, 160, 255 }; }
            if (i == 4 && g_tool == TOOL_PLACE_TRIANGLE) { isSelected = true; btnCol = (Color){ 240, 180, 20, 255 }; }
            if (i == 5 && g_tool == TOOL_POP_BALL)       { isSelected = true; btnCol = (Color){ 240, 80, 80, 255 }; }
            if (i == 6)                                  { btnCol = (Color){ 90, 45, 110, 255 }; }
        }

        DrawRectangleRounded(btnRect, 0.35f, 6, btnCol);
        if (isSelected) {
            DrawRectangleRoundedLines(btnRect, 0.35f, 6, WHITE);
        }

        // Button Labels
        if (i == 0) {
            DrawText("MODE:", (int)btnRect.x + 8, (int)btnRect.y + 6, 14, (Color){ 255, 230, 150, 255 });
            DrawText((g_gameMode == GAME_MODE_PINBALL) ? "PINBALL" : "SPACE", (int)btnRect.x + 8, (int)btnRect.y + 24, 16, WHITE);
        } else if (g_gameMode == GAME_MODE_FREE_SPACE) {
            switch (i) {
                case 1:
                    DrawText("BALL", (int)btnRect.x + 8, (int)btnRect.y + 6, 17, WHITE);
                    DrawText(ballNames[g_currentBallType], (int)btnRect.x + 8, (int)btnRect.y + 26, 13, (Color){ 255, 255, 200, 255 });
                    break;
                case 2:
                    DrawText("DRAW", (int)btnRect.x + 8, (int)btnRect.y + 6, 17, WHITE);
                    DrawText("RAMP", (int)btnRect.x + 8, (int)btnRect.y + 26, 13, (Color){ 255, 255, 200, 255 });
                    break;
                case 3:
                    DrawText("BUMP", (int)btnRect.x + 8, (int)btnRect.y + 6, 17, WHITE);
                    DrawText("ROUND", (int)btnRect.x + 8, (int)btnRect.y + 26, 13, (Color){ 255, 255, 200, 255 });
                    break;
                case 4:
                    DrawText("VORTEX", (int)btnRect.x + 8, (int)btnRect.y + 6, 17, WHITE);
                    DrawText("BLACKHOLE", (int)btnRect.x + 8, (int)btnRect.y + 26, 12, (Color){ 255, 255, 200, 255 });
                    break;
                case 5:
                    DrawText("GRAV", (int)btnRect.x + 8, (int)btnRect.y + 6, 17, WHITE);
                    DrawText(gravNames[g_gravityMode], (int)btnRect.x + 8, (int)btnRect.y + 26, 13, (Color){ 255, 255, 200, 255 });
                    break;
                case 6:
                    DrawText("CLEAR", (int)btnRect.x + 8, (int)btnRect.y + 6, 17, WHITE);
                    DrawText("ALL", (int)btnRect.x + 8, (int)btnRect.y + 26, 13, (Color){ 255, 255, 200, 255 });
                    break;
            }
        } else {
            // Pinball Mode Toolbar Labels
            switch (i) {
                case 1:
                    DrawText("PLUNGE", (int)btnRect.x + 8, (int)btnRect.y + 6, 16, WHITE);
                    DrawText("LAUNCH", (int)btnRect.x + 8, (int)btnRect.y + 26, 13, (Color){ 255, 255, 200, 255 });
                    break;
                case 2:
                    DrawText("DRAW", (int)btnRect.x + 8, (int)btnRect.y + 6, 17, WHITE);
                    DrawText("RAMP", (int)btnRect.x + 8, (int)btnRect.y + 26, 13, (Color){ 255, 255, 200, 255 });
                    break;
                case 3:
                    DrawText("ROUND", (int)btnRect.x + 8, (int)btnRect.y + 6, 16, WHITE);
                    DrawText("BUMPER", (int)btnRect.x + 8, (int)btnRect.y + 26, 13, (Color){ 255, 255, 200, 255 });
                    break;
                case 4:
                    DrawText("TRIANGLE", (int)btnRect.x + 8, (int)btnRect.y + 6, 15, WHITE);
                    DrawText("SLINGSHOT", (int)btnRect.x + 8, (int)btnRect.y + 26, 11, (Color){ 255, 255, 200, 255 });
                    break;
                case 5:
                    DrawText("POP!", (int)btnRect.x + 8, (int)btnRect.y + 6, 17, WHITE);
                    DrawText("BALL", (int)btnRect.x + 8, (int)btnRect.y + 26, 13, (Color){ 255, 255, 200, 255 });
                    break;
                case 6:
                    DrawText("RESET", (int)btnRect.x + 8, (int)btnRect.y + 6, 17, WHITE);
                    DrawText("TABLE", (int)btnRect.x + 8, (int)btnRect.y + 26, 13, (Color){ 255, 255, 200, 255 });
                    break;
            }
        }
    }

    // Visual touch indicator feedback ring (proves touchscreen contact in real-time)
    if (g_hasActiveTouch && g_activeInputPos.x >= 0 && g_activeInputPos.y >= 0) {
        DrawCircleLines((int)g_activeInputPos.x, (int)g_activeInputPos.y, 24.0f, (Color){ 255, 255, 255, 180 });
        DrawCircle((int)g_activeInputPos.x, (int)g_activeInputPos.y, 6.0f, (Color){ 255, 220, 60, 240 });
    }

    EndDrawing();
}

int main(void) {
    SetConfigFlags(FLAG_VSYNC_HINT);
    InitWindow(SCREEN_W, SCREEN_H, "Kids Physics Lab");
    SetTargetFPS(60);
    HideCursor();

    InitGameSounds();

    // Spawn friendly starting elements for Free Space mode
    SpawnBall((Vector2){ 250, 120 }, (Vector2){ 50, 0 }, BALL_RUBBER);
    SpawnBall((Vector2){ 500, 100 }, (Vector2){ -40, 0 }, BALL_BOWLING);
    SpawnBall((Vector2){ 750, 140 }, (Vector2){ 30, -20 }, BALL_BUBBLE);
    SpawnBall((Vector2){ 600, 180 }, (Vector2){ -80, 50 }, BALL_NEON);

    PlaceBumper((Vector2){ 350, 320 });
    PlaceBumper((Vector2){ 680, 320 });

    AddLineSegment((Vector2){ 150, 420 }, (Vector2){ 450, 500 });
    AddLineSegment((Vector2){ 550, 500 }, (Vector2){ 880, 420 });

    while (!WindowShouldClose()) {
        float dt = GetFrameTime();
        if (dt > 0.05f) dt = 0.05f;

        HandleTouchInput();
        UpdatePhysics(dt);
        DrawGame();
    }

    CloseGameSounds();
    CloseWindow();
    return 0;
}
