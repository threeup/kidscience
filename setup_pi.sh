#!/usr/bin/env bash
# ==============================================================================
# Kids Physics Lab - Fail-Safe Kiosk Setup for Raspberry Pi 3
# ==============================================================================
set -e

RED='\033[0;31m'
GREEN='\033[0;32m'
BLUE='\033[0;34m'
YELLOW='\033[1;33m'
CYAN='\033[0;36m'
NC='\033[0m'

echo -e "${BLUE}====================================================${NC}"
echo -e "${GREEN}   Kids Physics Lab - Auto Kiosk Setup for Pi 3    ${NC}"
echo -e "${BLUE}====================================================${NC}"

APP_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$APP_DIR"

if [ "$EUID" -eq 0 ]; then
    echo -e "${YELLOW}[!] Run as user 'pi', not directly as root.${NC}"
    exit 1
fi

# 1. Hardware Permissions & Groups
echo -e "\n${BLUE}[1/5] Configuring user permissions (video, input, audio)...${NC}"
sudo usermod -aG video,render,input,audio "$USER"

sudo tee /etc/udev/rules.d/99-evdev-kiosk.rules > /dev/null << 'EOF'
SUBSYSTEM=="input", GROUP="input", MODE="0660"
KERNEL=="card*", GROUP="video", MODE="0660"
KERNEL=="renderD*", GROUP="render", MODE="0660"
EOF
sudo udevadm control --reload-rules
sudo udevadm trigger

# 2. Check for Pre-compiled Raylib in APT (Debian Trixie has libraylib-dev!)
echo -e "\n${BLUE}[2/5] Checking for pre-compiled Raylib package...${NC}"
USE_PRECOMPILED=0

if apt-cache show libraylib-dev >/dev/null 2>&1; then
    echo -e "${GREEN}Found pre-compiled libraylib-dev in apt! Installing instantly...${NC}"
    sudo apt-get update -y
    sudo apt-get install -y --no-install-recommends \
        build-essential \
        libraylib-dev \
        cage \
        libasound2-dev
    USE_PRECOMPILED=1
else
    echo -e "${YELLOW}libraylib-dev not found in apt. Will build Raylib DRM from source safely.${NC}"
    sudo apt-get update -y
    sudo apt-get install -y --no-install-recommends \
        build-essential \
        git \
        pkg-config \
        libdrm-dev \
        libgbm-dev \
        libegl1-mesa-dev \
        libgles2-mesa-dev \
        libevdev-dev \
        libudev-dev \
        libasound2-dev
fi

# 3. Build Raylib DRM from source ONLY if pre-compiled package is not used
if [ "$USE_PRECOMPILED" -eq 0 ]; then
    if [ ! -f /usr/local/lib/libraylib.a ] && [ ! -f /usr/lib/libraylib.a ]; then
        echo -e "${CYAN}Building Raylib DRM with 1 core to prevent Pi 3 RAM exhaustion / crash...${NC}"
        echo -e "${YELLOW}NOTE: On a Pi 3, this takes about 90 seconds. Please do NOT press Ctrl+C!${NC}"
        
        # Temporary increase swap to avoid any memory kill
        if [ -f /etc/dphys-swapfile ]; then
            sudo sed -i 's/^CONF_SWAPSIZE=.*/CONF_SWAPSIZE=512/' /etc/dphys-swapfile || true
            sudo systemctl restart dphys-swapfile || true
        fi

        BUILD_DIR="$HOME/raylib_src"
        rm -rf "$BUILD_DIR"
        git clone --depth 1 https://github.com/raysan5/raylib.git "$BUILD_DIR"
        cd "$BUILD_DIR/src"
        
        # Compile strictly with -j1 and skip 3D models to save 50% compile time and RAM
        make clean || true
        make PLATFORM=PLATFORM_DRM RAYLIB_MODULE_MODELS=FALSE -j1
        sudo make install PLATFORM=PLATFORM_DRM
        sudo ldconfig
        
        cd "$APP_DIR"
        rm -rf "$BUILD_DIR"
        echo -e "${GREEN}Raylib DRM built and installed successfully!${NC}"
    fi
fi

# 4. Compile Kids Physics Game (takes only 2 seconds)
echo -e "\n${BLUE}[3/5] Compiling Kids Physics Game...${NC}"
make clean || true

if [ "$USE_PRECOMPILED" -eq 1 ]; then
    echo -e "${CYAN}Compiling against system libraylib...${NC}"
    gcc -O2 -Wall -std=c99 -D_DEFAULT_SOURCE -Isrc src/main.c -o kids_physics -lraylib -lm -lpthread -ldl -lasound
else
    echo -e "${CYAN}Compiling against Raylib DRM...${NC}"
    make PLATFORM=PLATFORM_DRM -j1
fi

if [ -f "$APP_DIR/kids_physics" ]; then
    echo -e "${GREEN}Game compiled successfully: $APP_DIR/kids_physics${NC}"
else
    echo -e "${RED}Compilation failed!${NC}"
    exit 1
fi

# 5. Disable Desktop (No X-Windows/Wayfire desktop manager)
echo -e "\n${BLUE}[4/5] Disabling desktop environment (forcing pure kiosk)...${NC}"
sudo systemctl set-default multi-user.target
sudo systemctl disable lightdm 2>/dev/null || true
if command -v raspi-config > /dev/null 2>&1; then
    sudo raspi-config nonint do_boot_behaviour B1 || true
fi

# 6. Configure systemd kiosk service
echo -e "\n${BLUE}[5/5] Installing auto-boot kiosk service...${NC}"
SERVICE_FILE="/etc/systemd/system/kids-physics.service"

if [ "$USE_PRECOMPILED" -eq 1 ]; then
    # Use cage kiosk compositor (Hardware accelerated DRM kiosk, zero desktop/windows)
    sudo tee "$SERVICE_FILE" > /dev/null << EOF
[Unit]
Description=Kids Physics Lab (Cage DRM Kiosk)
After=systemd-user-sessions.service plymouth-quit-wait.service
Conflicts=getty@tty1.service

[Service]
Type=simple
User=$USER
Group=$USER
WorkingDirectory=$APP_DIR
ExecStart=/usr/bin/cage -s -- $APP_DIR/kids_physics
Restart=always
RestartSec=2
StandardInput=tty
StandardOutput=journal
StandardError=journal
TTYPath=/dev/tty1
TTYReset=yes
TTYVHangup=yes
TTYVTDisallocate=yes
Environment=XDG_SEAT=seat0
Environment=WLR_LIBINPUT_NO_DEVICES=1

[Install]
WantedBy=multi-user.target
EOF
else
    # Direct DRM KMS service
    sudo tee "$SERVICE_FILE" > /dev/null << EOF
[Unit]
Description=Kids Physics Lab (Raylib DRM Kiosk)
After=systemd-user-sessions.service plymouth-quit-wait.service
Conflicts=getty@tty1.service

[Service]
Type=simple
User=$USER
Group=$USER
SupplementaryGroups=input video render audio
WorkingDirectory=$APP_DIR
ExecStart=$APP_DIR/kids_physics
Restart=always
RestartSec=2
StandardInput=tty
StandardOutput=journal
StandardError=journal
TTYPath=/dev/tty1
TTYReset=yes
TTYVHangup=yes
TTYVTDisallocate=yes
Environment=XDG_SEAT=seat0

[Install]
WantedBy=multi-user.target
EOF
fi

sudo systemctl daemon-reload
sudo systemctl enable kids-physics.service

echo -e "\n${GREEN}====================================================${NC}"
echo -e "${GREEN}        🎉 Setup Completed Successfully!            ${NC}"
echo -e "${GREEN}====================================================${NC}"
echo -e "Starting the Kids Physics Lab right now on your screen..."
sudo systemctl restart kids-physics.service
echo -e "${GREEN}Done! Check your 10.1\" touchscreen monitor!${NC}"
