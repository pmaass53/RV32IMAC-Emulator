#!/bin/bash

# Configuration Variables
INTERFACE_NAME="tap0"
INTERFACE_IP="192.168.100.1/24"

# FIX: Check $SUDO_USER first, fall back to $USER, then logname
TARGET_USER="${SUDO_USER:-${USER:-$(logname)}}"

# Logging Function
log_message() {
    local LEVEL="$1"
    local MSG="$2"
    echo "$(date '+%Y-%m-%d %H:%M:%S') [$LEVEL] - $MSG"
    
    if command -v logger &> /dev/null; then
        logger -t "tap-setup" "[$LEVEL] $MSG"
    fi
}

# Error Handling Function
error_exit() {
    log_message "ERROR" "$1"
    exit 1
}

# 1. Check if the interface already exists
if ip link show "$INTERFACE_NAME" &> /dev/null; then
    log_message "INFO" "TAP device '$INTERFACE_NAME' already exists. Skipping creation."
    
    # Verify if it has the correct IP assigned
    if ! ip addr show "$INTERFACE_NAME" | grep -q "${INTERFACE_IP%/*}"; then
        log_message "WARN" "Device exists but IP ${INTERFACE_IP} is missing. Attempting to assign..."
        sudo ip addr add "$INTERFACE_IP" dev "$INTERFACE_NAME" || error_exit "Failed to add IP to existing interface."
        sudo ip link set dev "$INTERFACE_NAME" up || error_exit "Failed to bring up existing interface."
        log_message "INFO" "Successfully configured existing interface."
    fi
    exit 0
fi

# 2. Enforce sudo/root privileges only when creating a new interface
if [ "$EUID" -ne 0 ] && [ -z "$SUDO_USER" ]; then
    log_message "INFO" "Interface does not exist. Root privileges required for creation."
    log_message "INFO" "Please run: sudo $0"
    exit 1
fi

# Double check that we aren't accidentally using root if a regular user invoked sudo
if [ "$TARGET_USER" = "root" ] && [ -n "$SUDO_USER" ]; then
    TARGET_USER="$SUDO_USER"
fi

log_message "INFO" "Creating TAP device '$INTERFACE_NAME' for user '$TARGET_USER'..."

# 3. Create the TAP device owned by the original user
ip tuntap add dev "$INTERFACE_NAME" mode tap user "$TARGET_USER" || \
    error_exit "Failed to create TAP device."

# 4. Assign IP Address
ip addr add "$INTERFACE_IP" dev "$INTERFACE_NAME" || \
    error_exit "Failed to assign IP address $INTERFACE_IP to $INTERFACE_NAME."

# 5. Bring the Interface Up
ip link set dev "$INTERFACE_NAME" up || \
    error_exit "Failed to bring up interface $INTERFACE_NAME."

log_message "INFO" "Successfully created and configured TAP device '$INTERFACE_NAME'."
