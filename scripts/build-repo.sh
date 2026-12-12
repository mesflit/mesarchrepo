#!/usr/bin/env bash
set -euo pipefail

# Build Arch Linux packages under packages/ in isolated temp directories,
# update x86_64/mesarchrepo.{db,files} with dereferenced copies for GitHub Raw,
# and generate x86_64/SHA256SUMS.

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
PACKAGES_DIR="${REPO_ROOT}/packages"
ARCH_DIR="${REPO_ROOT}/x86_64"
CACHE_DIR="${REPO_ROOT}/.build-cache"
SRC_CACHE_DIR="${CACHE_DIR}/sources"
REPO_NAME="mesarchrepo"

SELECTED_PKGS=()
DO_CLEAN=0
OFFLINE_MODE=0
SYNC_DEPS=0
SKIP_CHECK=0
NO_DEPS=0
SKIP_EXISTING=0

if [[ -t 1 ]]; then
    C_RESET=$'\033[0m'
    C_BOLD=$'\033[1m'
    C_GREEN=$'\033[1;32m'
    C_YELLOW=$'\033[1;33m'
    C_BLUE=$'\033[1;34m'
    C_RED=$'\033[1;31m'
else
    C_RESET='' C_BOLD='' C_GREEN='' C_YELLOW='' C_BLUE='' C_RED=''
fi

log_info()  { printf '%s[INFO]%s %s\n' "${C_BLUE}" "${C_RESET}" "$*"; }
log_ok()    { printf '%s[ OK ]%s %s\n' "${C_GREEN}" "${C_RESET}" "$*"; }
log_warn()  { printf '%s[WARN]%s %s\n' "${C_YELLOW}" "${C_RESET}" "$*" >&2; }
log_error() { printf '%s[ERR ]%s %s\n' "${C_RED}" "${C_RESET}" "$*" >&2; }

usage() {
    cat <<'EOF'
Usage: scripts/build-repo.sh [OPTIONS]

Build packages from packages/* in isolated temporary directories and update
the Arch Linux repository database in x86_64/.

Options:
  --pkg <name>         Build only the specified package (repeatable)
  --clean              Remove cached sources (.build-cache/) before building
  --no-sync, --offline Reuse cached sources and pass --holdver to makepkg
  --syncdeps           Pass -s to makepkg to install missing build dependencies
  --nodeps             Pass -d to makepkg to skip runtime/build dependency checks
  --nocheck            Skip check() phase during makepkg
  --skip-existing      Keep existing x86_64/<pkg> if built filename (version-rel) already exists
  -h, --help           Show this help message and exit

Examples:
  ./scripts/build-repo.sh
  ./scripts/build-repo.sh --pkg linuwu-sense-gui
  ./scripts/build-repo.sh --clean
  ./scripts/build-repo.sh --offline --pkg linuwu-sense-dkms
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --pkg)
            if [[ $# -lt 2 || -z "$2" ]]; then
                log_error "Option --pkg requires a package name."
                exit 1
            fi
            SELECTED_PKGS+=("$2")
            shift 2
            ;;
        --pkg=*)
            pkg_val="${1#*=}"
            if [[ -z "${pkg_val}" ]]; then
                log_error "Option --pkg= requires a package name."
                exit 1
            fi
            SELECTED_PKGS+=("${pkg_val}")
            shift
            ;;
        --clean)
            DO_CLEAN=1
            shift
            ;;
        --no-sync|--offline)
            OFFLINE_MODE=1
            shift
            ;;
        --syncdeps)
            SYNC_DEPS=1
            shift
            ;;
        --nodeps)
            NO_DEPS=1
            shift
            ;;
        --nocheck)
            SKIP_CHECK=1
            shift
            ;;
        --skip-existing)
            SKIP_EXISTING=1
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

if [[ "${EUID}" -eq 0 ]]; then
    log_error "makepkg cannot run as root. Run this script as a normal non-root user."
    exit 1
fi

for cmd in makepkg repo-add sha256sum; do
    if ! command -v "${cmd}" >/dev/null 2>&1; then
        log_error "Required command not found: ${cmd}"
        exit 1
    fi
done

if command -v bsdtar >/dev/null 2>&1; then
    TAR_BIN="bsdtar"
elif command -v tar >/dev/null 2>&1; then
    TAR_BIN="tar"
else
    log_error "Required archive tool not found: bsdtar or tar"
    exit 1
fi

get_pkg_field() {
    local pkg_file="$1"
    local field="$2"
    local value=""

    if value="$("${TAR_BIN}" -xOf "${pkg_file}" .PKGINFO 2>/dev/null | awk -F' = ' -v k="${field}" '$1 == k { print $2; exit }')" && [[ -n "${value}" ]]; then
        printf '%s\n' "${value}"
        return 0
    fi

    # Fallback parser for standard <pkgname>-<pkgver>-<pkgrel>-<arch>.pkg.tar.*
    local base
    base="$(basename "${pkg_file}")"
    base="${base%.pkg.tar.*}"
    local arch_part="${base##*-}"
    local rest="${base%-*}"
    local pkgrel_part="${rest##*-}"
    rest="${rest%-*}"
    local pkgver_part="${rest##*-}"
    local pkgname_part="${rest%-*}"

    case "${field}" in
        pkgname) printf '%s\n' "${pkgname_part}" ;;
        pkgver)  printf '%s-%s\n' "${pkgver_part}" "${pkgrel_part}" ;;
        arch)    printf '%s\n' "${arch_part}" ;;
        *)       return 1 ;;
    esac
}

if [[ "${DO_CLEAN}" -eq 1 ]]; then
    log_info "Cleaning build cache: ${CACHE_DIR}"
    rm -rf "${CACHE_DIR}"
fi

mkdir -p "${ARCH_DIR}" "${SRC_CACHE_DIR}"

if [[ "${#SELECTED_PKGS[@]}" -eq 0 ]]; then
    while IFS= read -r pkgbuild_path; do
        SELECTED_PKGS+=("$(basename "$(dirname "${pkgbuild_path}")")")
    done < <(find "${PACKAGES_DIR}" -mindepth 2 -maxdepth 2 -name PKGBUILD | LC_ALL=C sort)
fi

if [[ "${#SELECTED_PKGS[@]}" -eq 0 ]]; then
    log_error "No packages with a PKGBUILD found under ${PACKAGES_DIR}."
    exit 1
fi

for pkg in "${SELECTED_PKGS[@]}"; do
    if [[ ! -f "${PACKAGES_DIR}/${pkg}/PKGBUILD" ]]; then
        log_error "Package not found or missing PKGBUILD: ${PACKAGES_DIR}/${pkg}"
        exit 1
    fi
done

WORK_DIR="$(mktemp -d "${TMPDIR:-/tmp}/mesarchrepo-build.XXXXXX")"
cleanup() {
    rm -rf "${WORK_DIR}"
}
trap cleanup EXIT

mkdir -p "${WORK_DIR}/pkgbuild" "${WORK_DIR}/build" "${WORK_DIR}/out" "${WORK_DIR}/logs"

makepkg_args=(-f --noconfirm)
if [[ "${OFFLINE_MODE}" -eq 1 ]]; then
    makepkg_args+=(--holdver)
fi
if [[ "${SYNC_DEPS}" -eq 1 ]]; then
    makepkg_args+=(-s)
fi
if [[ "${NO_DEPS}" -eq 1 ]]; then
    makepkg_args+=(-d)
fi
if [[ "${SKIP_CHECK}" -eq 1 ]]; then
    makepkg_args+=(--nocheck)
fi

# Generate a temporary makepkg.conf override guaranteeing portable x86-64 CFLAGS
# even when building on hosts whose /etc/makepkg.conf sets -march=native.
PORTABLE_CFLAGS="-march=x86-64 -mtune=generic -O2 -pipe -fno-plt -fexceptions -Wp,-D_FORTIFY_SOURCE=3 -Wformat -Werror=format-security -fstack-clash-protection -fcf-protection"
MAKEPKG_CONF_TMP="${WORK_DIR}/makepkg.conf"
cat > "${MAKEPKG_CONF_TMP}" <<EOF
source /etc/makepkg.conf
CFLAGS="${PORTABLE_CFLAGS}"
CXXFLAGS="${PORTABLE_CFLAGS} -Wp,-D_GLIBCXX_ASSERTIONS"
EOF
makepkg_args+=(--config "${MAKEPKG_CONF_TMP}")

log_info "Building packages: ${SELECTED_PKGS[*]}"
if [[ "${OFFLINE_MODE}" -eq 1 ]]; then
    log_info "Offline/no-sync mode enabled (reusing ${SRC_CACHE_DIR} with --holdver)."
fi

BUILT_COUNT=0
for pkg in "${SELECTED_PKGS[@]}"; do
    log_info "=== Building ${pkg} ==="
    pkg_work="${WORK_DIR}/pkgbuild/${pkg}"
    pkg_build="${WORK_DIR}/build/${pkg}"
    pkg_out="${WORK_DIR}/out/${pkg}"
    mkdir -p "${pkg_work}" "${pkg_build}" "${pkg_out}"

    cp -a "${PACKAGES_DIR}/${pkg}/." "${pkg_work}/"

    (
        cd "${pkg_work}"
        MESARCH_REPO_ROOT="${REPO_ROOT}" \
        BUILDDIR="${pkg_build}" \
        PKGDEST="${pkg_out}" \
        SRCDEST="${SRC_CACHE_DIR}" \
        LOGDEST="${WORK_DIR}/logs" \
        makepkg "${makepkg_args[@]}"
    )

    shopt -s nullglob
    produced=("${pkg_out}"/*.pkg.tar.zst)
    shopt -u nullglob

    if [[ "${#produced[@]}" -eq 0 ]]; then
        log_error "No .pkg.tar.zst artifacts produced for ${pkg}."
        exit 1
    fi

    for new_pkg in "${produced[@]}"; do
        new_base="$(basename "${new_pkg}")"
        new_pkgname="$(get_pkg_field "${new_pkg}" pkgname)"

        if [[ "${new_pkgname}" == *-debug ]]; then
            log_info "Skipping debug split package: ${new_base}"
            continue
        fi

        if [[ "${SKIP_EXISTING}" -eq 1 && -f "${ARCH_DIR}/${new_base}" ]]; then
            log_info "Preserving immutable published package in x86_64/: ${new_base} (same version-rel)."
            continue
        fi

        # Remove older duplicate versions of the same package in x86_64/
        shopt -s nullglob
        for existing_pkg in "${ARCH_DIR}"/*.pkg.tar.zst; do
            existing_pkgname="$(get_pkg_field "${existing_pkg}" pkgname)"
            if [[ "${existing_pkgname}" == "${new_pkgname}" ]]; then
                log_info "Replacing previous package in x86_64/: $(basename "${existing_pkg}")"
                rm -f "${existing_pkg}" "${existing_pkg}.sig"
            fi
        done
        shopt -u nullglob

        cp -f "${new_pkg}" "${ARCH_DIR}/${new_base}"
        log_ok "Staged ${new_base} -> x86_64/"
        BUILT_COUNT=$((BUILT_COUNT + 1))
    done
done

shopt -s nullglob
repo_pkgs=("${ARCH_DIR}"/*.pkg.tar.zst)
shopt -u nullglob

if [[ "${#repo_pkgs[@]}" -eq 0 ]]; then
    log_error "No packages available in ${ARCH_DIR} to generate repository database."
    exit 1
fi

if [[ "${SKIP_EXISTING}" -eq 1 && "${BUILT_COUNT}" -eq 0 && -f "${ARCH_DIR}/${REPO_NAME}.db" && ! -L "${ARCH_DIR}/${REPO_NAME}.db" && -f "${ARCH_DIR}/${REPO_NAME}.files" && ! -L "${ARCH_DIR}/${REPO_NAME}.files" && -f "${ARCH_DIR}/SHA256SUMS" ]]; then
    log_ok "All built package versions already exist in x86_64/; repository database left untouched."
    exit 0
fi

log_info "Generating Arch repository database in ${ARCH_DIR}..."
rm -f \
    "${ARCH_DIR}/${REPO_NAME}.db" \
    "${ARCH_DIR}/${REPO_NAME}.db.tar.gz" \
    "${ARCH_DIR}/${REPO_NAME}.files" \
    "${ARCH_DIR}/${REPO_NAME}.files.tar.gz" \
    "${ARCH_DIR}"/*.old

repo-add -R "${ARCH_DIR}/${REPO_NAME}.db.tar.gz" "${repo_pkgs[@]}"

# CRITICAL GITHUB RAW FIX:
# raw.githubusercontent.com serves git symlinks as plain text target paths,
# which breaks pacman -Sy. Replace symlinks with real binary copies.
rm -f "${ARCH_DIR}/${REPO_NAME}.db" "${ARCH_DIR}/${REPO_NAME}.files"
cp -f "${ARCH_DIR}/${REPO_NAME}.db.tar.gz" "${ARCH_DIR}/${REPO_NAME}.db"
cp -f "${ARCH_DIR}/${REPO_NAME}.files.tar.gz" "${ARCH_DIR}/${REPO_NAME}.files"
rm -f "${ARCH_DIR}"/*.old

for db_file in "${ARCH_DIR}/${REPO_NAME}.db" "${ARCH_DIR}/${REPO_NAME}.files"; do
    if [[ -L "${db_file}" || ! -f "${db_file}" ]]; then
        log_error "Expected regular file (not symlink) for ${db_file}."
        exit 1
    fi
done
log_ok "Dereferenced ${REPO_NAME}.db and ${REPO_NAME}.files for GitHub Raw compatibility."

log_info "Generating ${ARCH_DIR}/SHA256SUMS..."
(
    cd "${ARCH_DIR}"
    LC_ALL=C sha256sum \
        *.pkg.tar.zst \
        "${REPO_NAME}.db" \
        "${REPO_NAME}.db.tar.gz" \
        "${REPO_NAME}.files" \
        "${REPO_NAME}.files.tar.gz" \
        > SHA256SUMS
)
log_ok "Updated x86_64/SHA256SUMS."

printf '\n%s=== Repository Summary (x86_64/) ===%s\n' "${C_BOLD}" "${C_RESET}"
printf '%-24s %-22s %-8s %10s  %s\n' "PACKAGE" "VERSION" "ARCH" "SIZE" "FILE"
printf '%-24s %-22s %-8s %10s  %s\n' "------------------------" "----------------------" "--------" "----------" "----------------------------------------"
for pkg_file in "${repo_pkgs[@]}"; do
    p_name="$(get_pkg_field "${pkg_file}" pkgname)"
    p_ver="$(get_pkg_field "${pkg_file}" pkgver)"
    p_arch="$(get_pkg_field "${pkg_file}" arch)"
    p_size="$(du -h "${pkg_file}" | awk '{print $1}')"
    printf '%-24s %-22s %-8s %10s  %s\n' "${p_name}" "${p_ver}" "${p_arch}" "${p_size}" "$(basename "${pkg_file}")"
done
printf '\n'
log_ok "Done! Built ${BUILT_COUNT} package(s); repository contains ${#repo_pkgs[@]} package(s)."
