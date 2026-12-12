#!/usr/bin/env bash
set -euo pipefail

# Configure (or remove) the [mesarchrepo] Arch Linux repository in /etc/pacman.conf.
# Safe for non-interactive execution via:
#   curl -fsSL https://raw.githubusercontent.com/mesflit/mesarchrepo/main/install-repo.sh | sudo bash

REPO_NAME="mesarchrepo"
REPO_SERVER='https://raw.githubusercontent.com/mesflit/mesarchrepo/main/$arch'
PACMAN_CONF="/etc/pacman.conf"

MODE="install"
INSTALL_ALL=0

if [[ -t 1 ]]; then
    C_RESET=$'\033[0m'
    C_GREEN=$'\033[1;32m'
    C_YELLOW=$'\033[1;33m'
    C_BLUE=$'\033[1;34m'
    C_RED=$'\033[1;31m'
else
    C_RESET='' C_GREEN='' C_YELLOW='' C_BLUE='' C_RED=''
fi

log_info()  { printf '%s[INFO]%s %s\n' "${C_BLUE}" "${C_RESET}" "$*"; }
log_ok()    { printf '%s[ OK ]%s %s\n' "${C_GREEN}" "${C_RESET}" "$*"; }
log_warn()  { printf '%s[WARN]%s %s\n' "${C_YELLOW}" "${C_RESET}" "$*" >&2; }
log_error() { printf '%s[ERR ]%s %s\n' "${C_RED}" "${C_RESET}" "$*" >&2; }

usage() {
    cat <<'EOF'
Usage: install-repo.sh [OPTIONS]

Add or remove the [mesarchrepo] Arch Linux repository in /etc/pacman.conf.

Options:
  --install-all   Add [mesarchrepo], install matching kernel headers (if found),
                  linuwu-sense-dkms, and linuwu-sense-gui, and add $SUDO_USER
                  to the linuwu_sense group
  --uninstall     Remove the [mesarchrepo] block from /etc/pacman.conf
  -h, --help      Show this help message and exit

Examples:
  curl -fsSL https://raw.githubusercontent.com/mesflit/mesarchrepo/main/install-repo.sh | sudo bash
  curl -fsSL https://raw.githubusercontent.com/mesflit/mesarchrepo/main/install-repo.sh | sudo bash -s -- --install-all
  curl -fsSL https://raw.githubusercontent.com/mesflit/mesarchrepo/main/install-repo.sh | sudo bash -s -- --uninstall
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --install-all)
            MODE="install"
            INSTALL_ALL=1
            shift
            ;;
        --uninstall)
            MODE="uninstall"
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            log_error "Unknown option: $1"
            usage >&2
            exit 1
            ;;
    esac
done

if [[ "${EUID}" -ne 0 ]]; then
    log_error "This script must be run as root (e.g. with sudo)."
    exit 1
fi

if ! command -v pacman >/dev/null 2>&1 || [[ ! -f "${PACMAN_CONF}" ]]; then
    log_error "Arch Linux / pacman not detected (${PACMAN_CONF} or pacman missing)."
    exit 1
fi

backup_pacman_conf() {
    local ts backup_path
    ts="$(date +%Y%m%d-%H%M%S)"
    backup_path="${PACMAN_CONF}.bak.${ts}"
    cp -a "${PACMAN_CONF}" "${backup_path}"
    log_info "Backed up ${PACMAN_CONF} -> ${backup_path}"
}

repo_exists() {
    grep -Eq "^[[:space:]]*\[${REPO_NAME}\][[:space:]]*$" "${PACMAN_CONF}"
}

do_uninstall() {
    if ! repo_exists; then
        log_info "[${REPO_NAME}] is not present in ${PACMAN_CONF}. Nothing to remove."
        return 0
    fi

    backup_pacman_conf

    local tmp_conf
    tmp_conf="$(mktemp "${TMPDIR:-/tmp}/pacman.conf.XXXXXX")"
    trap 'rm -f "${tmp_conf}"' RETURN

    awk -v repo="[${REPO_NAME}]" '
        BEGIN { skip = 0 }
        /^[[:space:]]*\[[^]]+\][[:space:]]*$/ {
            line = $0
            gsub(/^[[:space:]]+|[[:space:]]+$/, "", line)
            if (line == repo) {
                skip = 1
                next
            } else {
                skip = 0
            }
        }
        !skip { print }
    ' "${PACMAN_CONF}" > "${tmp_conf}"

    if [[ ! -s "${tmp_conf}" ]]; then
        log_error "Refusing to write empty ${PACMAN_CONF}; original file left untouched."
        exit 1
    fi

    install -m 644 "${tmp_conf}" "${PACMAN_CONF}"
    log_ok "Removed [${REPO_NAME}] from ${PACMAN_CONF}."

    log_info "Refreshing pacman databases..."
    pacman -Sy
    log_ok "Uninstall complete."
}

detect_kernel_headers() {
    local pkgbase_file="/usr/lib/modules/$(uname -r)/pkgbase"
    if [[ -r "${pkgbase_file}" ]]; then
        local pkgbase
        pkgbase="$(tr -d '[:space:]' < "${pkgbase_file}")"
        if [[ -n "${pkgbase}" ]]; then
            printf '%s-headers\n' "${pkgbase}"
            return 0
        fi
    fi
    return 1
}

do_install() {
    if repo_exists; then
        log_info "[${REPO_NAME}] is already configured in ${PACMAN_CONF}; skipping duplicate entry."
    else
        backup_pacman_conf
        cat >> "${PACMAN_CONF}" <<EOF

[${REPO_NAME}]
SigLevel = Optional TrustAll
Server = ${REPO_SERVER}
EOF
        log_ok "Added [${REPO_NAME}] to ${PACMAN_CONF}."
    fi

    log_info "Synchronizing pacman package databases..."
    pacman -Sy
    log_ok "Repository [${REPO_NAME}] is ready."

    if [[ "${INSTALL_ALL}" -eq 1 ]]; then
        local pkgs_to_install=()
        local headers_pkg=""

        if headers_pkg="$(detect_kernel_headers)"; then
            if pacman -Qq "${headers_pkg}" >/dev/null 2>&1; then
                log_info "Kernel headers already installed: ${headers_pkg}"
            elif pacman -Si "${headers_pkg}" >/dev/null 2>&1; then
                log_info "Detected running kernel headers package: ${headers_pkg}"
                pkgs_to_install+=("${headers_pkg}")
            else
                log_warn "Could not find '${headers_pkg}' in pacman repositories. Please ensure matching kernel headers are installed for DKMS."
            fi
        else
            log_warn "Could not auto-detect running kernel pkgbase. Ensure matching kernel headers (e.g. linux-headers, linux-zen-headers, linux-cachyos-headers) are installed."
        fi

        pkgs_to_install+=(linuwu-sense-dkms linuwu-sense-gui)

        log_info "Installing packages: ${pkgs_to_install[*]}"
        pacman -S --needed --noconfirm "${pkgs_to_install[@]}"
        log_ok "Installed ${pkgs_to_install[*]}."

        local target_user="${SUDO_USER:-}"
        if [[ -n "${target_user}" && "${target_user}" != "root" ]] && id -u "${target_user}" >/dev/null 2>&1; then
            if getent group linuwu_sense >/dev/null 2>&1; then
                usermod -aG linuwu_sense "${target_user}"
                log_ok "Added user '${target_user}' to group 'linuwu_sense'."
                log_info "Log out and back in (or reboot) for kernel module & group changes to take effect."
            else
                log_warn "Group 'linuwu_sense' not found yet. Run: sudo systemd-sysusers && sudo usermod -aG linuwu_sense ${target_user}"
            fi
        else
            log_info "Remember to add your user to the 'linuwu_sense' group:"
            log_info "  sudo usermod -aG linuwu_sense <your-username>"
        fi
    else
        cat <<'EOF'

Next steps:
  1. Ensure your running kernel's headers are installed (e.g. linux-headers,
     linux-zen-headers, or linux-cachyos-headers).
  2. Install the packages:
       sudo pacman -S linuwu-sense-dkms linuwu-sense-gui
  3. Add your user to the 'linuwu_sense' group and reboot:
       sudo usermod -aG linuwu_sense "$USER"
EOF
    fi
}

case "${MODE}" in
    install)   do_install ;;
    uninstall) do_uninstall ;;
esac
