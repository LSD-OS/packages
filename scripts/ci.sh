#!/usr/bin/env bash
# CI local e remoto para LSD-OS/packages (Seção 5.4)
# Executa namcap, shellcheck, verificação de checksums, updpkgsums e build em container limpo.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

STRICT=false
BUILD_DEP_MODE="auto" # auto | nodeps | syncdeps
DOCKER_IMAGE="${LSD_CI_IMAGE:-archlinux:latest}"

usage() {
    cat <<'EOF'
Uso: ./scripts/ci.sh [opções] <comando> [pacote...]

Comandos:
  lint [pkg...]            Executa namcap + shellcheck + verificação de checksums (padrão: todos)
  namcap [pkg...]          Executa namcap nos PKGBUILDs
  shellcheck [pkg...]      Executa shellcheck nos scripts shell e init scripts OpenRC
  checksums [pkg...]       Verifica checksums dos arquivos locais nos PKGBUILDs (sem rede)
  updpkgsums [pkg...]      Atualiza checksums com updpkgsums (sem args: pacotes apenas locais)
  container-lint [pkg...]  Executa 'lint' dentro de um container limpo (archlinux:latest)
  build <pkg...>           Compila pacote(s) em container limpo e valida .pkg.tar.zst com namcap

Opções:
  --strict                 Falha também em warnings (W:) do namcap
  --nodeps                 Força makepkg -d no comando 'build'
  --syncdeps               Força makepkg -s no comando 'build'
  --image <imagem>         Imagem Docker usada em build/container-lint (padrão: archlinux:latest)
  -h, --help               Mostra esta ajuda
EOF
}

log_section() {
    printf '\n==> %s\n' "$1"
}

log_ok() {
    printf '  [OK] %s\n' "$1"
}

log_warn() {
    printf '  [WARN] %s\n' "$1" >&2
}

log_err() {
    printf '  [ERRO] %s\n' "$1" >&2
}

require_cmd() {
    local cmd="$1"
    if ! command -v "$cmd" >/dev/null 2>&1; then
        log_err "Comando obrigatório não encontrado: $cmd"
        return 1
    fi
}

validate_pkg_name() {
    local pkg="$1"
    if [[ ! "$pkg" =~ ^[a-zA-Z0-9][a-zA-Z0-9._+-]*$ ]] || [[ "$pkg" == *".."* ]]; then
        log_err "Nome de pacote inválido: ${pkg}"
        return 1
    fi
}

resolve_packages() {
    local -n _out="$1"
    shift
    _out=()

    if [ "$#" -gt 0 ]; then
        local pkg
        for pkg in "$@"; do
            pkg="${pkg%/}"
            validate_pkg_name "$pkg"
            if [ ! -f "${REPO_ROOT}/${pkg}/PKGBUILD" ]; then
                log_err "PKGBUILD não encontrado em: ${pkg}/PKGBUILD"
                return 1
            fi
            _out+=("$pkg")
        done
    else
        local p dir
        while IFS= read -r p; do
            dir="${p#"${REPO_ROOT}/"}"
            dir="${dir%/PKGBUILD}"
            validate_pkg_name "$dir"
            _out+=("$dir")
        done < <(find "${REPO_ROOT}" -mindepth 2 -maxdepth 2 -name PKGBUILD | sort)
    fi
}

run_namcap() {
    require_cmd namcap
    log_section "namcap (PKGBUILDs)"

    local -a pkgs=()
    resolve_packages pkgs "$@"

    local failed=0
    local pkg output rc
    for pkg in "${pkgs[@]}"; do
        rc=0
        output="$(namcap "${REPO_ROOT}/${pkg}/PKGBUILD" 2>&1)" || rc=$?
        if [ "$rc" -ne 0 ]; then
            [ -n "$output" ] && printf '%s\n' "$output"
            log_err "${pkg}/PKGBUILD: namcap falhou com código de saída ${rc}"
            failed=1
        elif [ -n "$output" ]; then
            printf '%s\n' "$output"
            if grep -q ' E: ' <<< "$output"; then
                log_err "${pkg}/PKGBUILD falhou no namcap (erros encontrados)"
                failed=1
            elif [ "$STRICT" = true ] && grep -q ' W: ' <<< "$output"; then
                log_err "${pkg}/PKGBUILD falhou no namcap (--strict: warnings encontrados)"
                failed=1
            else
                log_warn "${pkg}/PKGBUILD possui warnings no namcap"
            fi
        else
            log_ok "${pkg}/PKGBUILD"
        fi
    done

    return "$failed"
}

run_shellcheck() {
    require_cmd shellcheck
    log_section "shellcheck (scripts shell e init scripts OpenRC)"

    local -a pkgs=()
    resolve_packages pkgs "$@"

    local failed=0
    local checked=0
    local pkg file first_line rel

    for pkg in "${pkgs[@]}"; do
        while IFS= read -r file; do
            rel="${file#"${REPO_ROOT}/"}"
            first_line="$(head -n 1 "$file" 2>/dev/null || true)"
            case "$first_line" in
                "#!/"*openrc-run*)
                    checked=$((checked + 1))
                    if shellcheck -S warning -s sh -e SC2034,SC3043 "$file"; then
                        log_ok "${rel} (openrc-run)"
                    else
                        log_err "${rel} falhou no shellcheck"
                        failed=1
                    fi
                    ;;
                "#!/bin/sh"*|"#!/usr/bin/sh"*|"#!/bin/bash"*|"#!/usr/bin/bash"*|"#!/bin/dash"*|"#!/usr/bin/dash"*|"#!/bin/ksh"*|"#!/usr/bin/ksh"*|"#!/bin/ash"*|"#!/usr/bin/ash"*|"#!/usr/bin/env sh"*|"#!/usr/bin/env bash"*|"#!/usr/bin/env dash"*|"#!/usr/bin/env ksh"*|"#!/usr/bin/env -S sh"*|"#!/usr/bin/env -S bash"*)
                    checked=$((checked + 1))
                    if shellcheck -S warning "$file"; then
                        log_ok "${rel}"
                    else
                        log_err "${rel} falhou no shellcheck"
                        failed=1
                    fi
                    ;;
            esac
        done < <(find "${REPO_ROOT}/${pkg}" -mindepth 1 -maxdepth 2 -type f \
            ! -name PKGBUILD \
            ! -path '*/src/*' \
            ! -path '*/pkg/*' | sort)
    done

    # Quando rodando no repositório inteiro, valida também o próprio scripts/ci.sh
    if [ "$#" -eq 0 ]; then
        checked=$((checked + 1))
        if shellcheck -S warning "${SCRIPT_DIR}/ci.sh"; then
            log_ok "scripts/ci.sh"
        else
            log_err "scripts/ci.sh falhou no shellcheck"
            failed=1
        fi
    fi

    if [ "$checked" -eq 0 ]; then
        log_warn "Nenhum script shell encontrado nos pacotes selecionados"
    fi

    return "$failed"
}

check_pkg_checksums() {
    local pkg="$1"
    local pkg_dir="${REPO_ROOT}/${pkg}"

    (
        # shellcheck disable=SC2034
        CARCH="x86_64"
        # shellcheck disable=SC2034
        source=() sha256sums=() b2sums=() sha512sums=() md5sums=()
        # shellcheck disable=SC2034
        source_x86_64=() sha256sums_x86_64=() b2sums_x86_64=() sha512sums_x86_64=() md5sums_x86_64=()

        # shellcheck disable=SC1091
        source "${pkg_dir}/PKGBUILD"

        verify_source_group() {
            local suffix="$1"
            local -n _srcs="source${suffix}"
            local -n _sha256="sha256sums${suffix}"
            local -n _b2="b2sums${suffix}"
            local -n _sha512="sha512sums${suffix}"
            local -n _md5="md5sums${suffix}"

            if [ "${#_srcs[@]}" -eq 0 ]; then
                return 0
            fi

            local algo="" sum_cmd=""
            local -a sums=()
            if [ "${#_sha256[@]}" -gt 0 ]; then
                algo="sha256sums${suffix}"; sum_cmd="sha256sum"; sums=("${_sha256[@]}")
            elif [ "${#_b2[@]}" -gt 0 ]; then
                algo="b2sums${suffix}"; sum_cmd="b2sum"; sums=("${_b2[@]}")
            elif [ "${#_sha512[@]}" -gt 0 ]; then
                algo="sha512sums${suffix}"; sum_cmd="sha512sum"; sums=("${_sha512[@]}")
            elif [ "${#_md5[@]}" -gt 0 ]; then
                algo="md5sums${suffix}"; sum_cmd="md5sum"; sums=("${_md5[@]}")
            else
                echo "  [ERRO] ${pkg}/PKGBUILD: source${suffix}=() definido sem array de checksums" >&2
                return 1
            fi

            if [ "${#sums[@]}" -ne "${#_srcs[@]}" ]; then
                echo "  [ERRO] ${pkg}/PKGBUILD: ${algo} (${#sums[@]}) diverge de source${suffix} (${#_srcs[@]})" >&2
                return 1
            fi

            local group_failed=0 i entry uri expected actual
            for i in "${!_srcs[@]}"; do
                entry="${_srcs[$i]}"
                if [[ "$entry" == *"::"* ]]; then
                    uri="${entry#*::}"
                else
                    uri="$entry"
                fi

                # Ignora fontes remotas (http/https/git+https/etc.) na verificação offline
                if [[ "$uri" == *"://"* ]]; then
                    continue
                fi

                expected="${sums[$i]}"
                if [ ! -f "${pkg_dir}/${uri}" ]; then
                    echo "  [ERRO] ${pkg}/PKGBUILD: arquivo local ausente: ${uri}" >&2
                    group_failed=1
                    continue
                fi

                if [ "$expected" = "SKIP" ]; then
                    echo "  [ERRO] ${pkg}/PKGBUILD: arquivo local '${uri}' usa 'SKIP' (rode './scripts/ci.sh updpkgsums ${pkg}')" >&2
                    group_failed=1
                    continue
                fi

                actual="$("$sum_cmd" "${pkg_dir}/${uri}" | awk '{print $1}')"
                if [ "$actual" != "$expected" ]; then
                    echo "  [ERRO] ${pkg}/PKGBUILD: checksum inválido para '${uri}' (${algo})" >&2
                    echo "         esperado: ${expected}" >&2
                    echo "         atual:    ${actual}" >&2
                    echo "         rode './scripts/ci.sh updpkgsums ${pkg}' para atualizar" >&2
                    group_failed=1
                fi
            done

            return "$group_failed"
        }

        local failed=0
        verify_source_group "" || failed=1
        verify_source_group "_${CARCH}" || failed=1
        exit "$failed"
    )
}

run_checksums() {
    log_section "checksums (fontes locais)"

    local -a pkgs=()
    resolve_packages pkgs "$@"

    local failed=0 pkg
    for pkg in "${pkgs[@]}"; do
        if check_pkg_checksums "$pkg"; then
            log_ok "${pkg}/PKGBUILD"
        else
            failed=1
        fi
    done

    return "$failed"
}

pkg_has_remote_sources() {
    local pkg_dir="$1"
    (
        # shellcheck disable=SC2034
        CARCH="x86_64"
        source=()
        source_x86_64=()
        # shellcheck disable=SC1091
        source "${pkg_dir}/PKGBUILD"
        local entry uri
        for entry in "${source[@]}" "${source_x86_64[@]}"; do
            if [[ "$entry" == *"::"* ]]; then
                uri="${entry#*::}"
            else
                uri="$entry"
            fi
            if [[ "$uri" == *"://"* ]]; then
                exit 0
            fi
        done
        exit 1
    )
}

run_updpkgsums() {
    require_cmd updpkgsums
    log_section "updpkgsums"

    local explicit=false
    [ "$#" -gt 0 ] && explicit=true

    local -a pkgs=()
    resolve_packages pkgs "$@"

    local pkg
    for pkg in "${pkgs[@]}"; do
        if [ "$explicit" = false ] && pkg_has_remote_sources "${REPO_ROOT}/${pkg}"; then
            log_warn "${pkg}: possui fontes remotas; pulando (passe '${pkg}' explicitamente para atualizar)"
            continue
        fi
        printf '==> Atualizando checksums: %s\n' "$pkg"
        (cd "${REPO_ROOT}/${pkg}" && updpkgsums)
        log_ok "${pkg}/PKGBUILD atualizado"
    done
}

run_lint() {
    local failed=0
    run_namcap "$@" || failed=1
    run_shellcheck "$@" || failed=1
    run_checksums "$@" || failed=1
    return "$failed"
}

run_container_lint() {
    require_cmd docker
    log_section "container-lint (${DOCKER_IMAGE})"

    local -a container_args=("lint")
    if [ "$STRICT" = true ]; then
        container_args=("--strict" "lint")
    fi
    if [ "$#" -gt 0 ]; then
        container_args+=("$@")
    fi

    docker run --rm \
        -v "${REPO_ROOT}:/repo:ro" \
        "$DOCKER_IMAGE" \
        bash -euc '
            pacman -Syu --noconfirm namcap shellcheck pacman-contrib >/dev/null
            /repo/scripts/ci.sh "$@"
        ' -- "${container_args[@]}"
}

run_build() {
    require_cmd docker
    if [ "$#" -eq 0 ]; then
        log_err "Informe ao menos um pacote para compilar (ex: ./scripts/ci.sh build lsd-settings)"
        return 1
    fi

    local -a pkgs=()
    resolve_packages pkgs "$@"

    local failed=0 pkg
    for pkg in "${pkgs[@]}"; do
        log_section "build em container limpo: ${pkg} (modo deps: ${BUILD_DEP_MODE}, imagem ${DOCKER_IMAGE})"

        if docker run --rm \
            -e PKG="$pkg" \
            -e BUILD_DEP_MODE="$BUILD_DEP_MODE" \
            -e STRICT="$STRICT" \
            -v "${REPO_ROOT}:/repo:ro" \
            "$DOCKER_IMAGE" \
            bash -euc '
                if [[ ! "$PKG" =~ ^[a-zA-Z0-9][a-zA-Z0-9._+-]*$ ]] || [[ "$PKG" == *".."* ]]; then
                    echo "ERRO: nome de pacote inválido: ${PKG}" >&2
                    exit 1
                fi

                pacman-key --init >/dev/null 2>&1 || true
                pacman-key --populate archlinux >/dev/null 2>&1
                pacman -Sy --noconfirm --disable-download-timeout archlinux-keyring >/dev/null

                # Importa e confia localmente apenas nos fingerprints fixos oficiais
                # (Chaotic-AUR, Artix Buildbot, CachyOS, LSD_OS) — nunca usar SigLevel = Never.
                pacman-key --recv-keys \
                    EF925EA60F33D0CB85C44AD13056513887B78AEB \
                    0A3EB6BB142C56653300420C1247D995F165BBAC \
                    882DCFE48E2051D48E2562ABF3B607488DB35A47 \
                    --keyserver hkps://keyserver.ubuntu.com >/dev/null
                pacman-key --lsign-key EF925EA60F33D0CB85C44AD13056513887B78AEB >/dev/null
                pacman-key --lsign-key 0A3EB6BB142C56653300420C1247D995F165BBAC >/dev/null
                pacman-key --lsign-key 882DCFE48E2051D48E2562ABF3B607488DB35A47 >/dev/null

                if [ -f /repo/lsd-keyring/lsd.key ]; then
                    pacman-key --add /repo/lsd-keyring/lsd.key >/dev/null
                    pacman-key --lsign-key ACED28D796B1606F89CCB0C71BE789704B4B4D36 >/dev/null
                fi

                # Precedência LSD_OS + Artix ANTES de Arch [extra] (sem [core] do Arch)
                # para que pacotes sem systemd (ex: budgie-session de [lsd], *-openrc de [world]/[galaxy])
                # tenham prioridade sobre equivalentes com systemd do Arch.
                cat > /etc/pacman.conf << "PACMAN_EOF"
[options]
Architecture = auto
ParallelDownloads = 5
SigLevel = Required DatabaseOptional
LocalFileSigLevel = Optional
IgnorePkg = runit runit-rc s6 s6-rc dinit dinit-rc systemd systemd-libs systemd-sysvcompat

[lsd]
Server = https://raw.githubusercontent.com/LSD-OS/repository/main/x86_64/

[system]
Server = https://mirrors.dotsrc.org/artix-linux/repos/system/os/x86_64
Server = https://mirror.pascalpuffke.de/artix-linux/system/os/x86_64

[world]
Server = https://mirrors.dotsrc.org/artix-linux/repos/world/os/x86_64
Server = https://mirror.pascalpuffke.de/artix-linux/world/os/x86_64

[galaxy]
Server = https://mirrors.dotsrc.org/artix-linux/repos/galaxy/os/x86_64
Server = https://mirror.pascalpuffke.de/artix-linux/galaxy/os/x86_64

[chaotic-aur]
Server = https://cdn-mirror.chaotic.cx/chaotic-aur/x86_64
Server = https://geo-mirror.chaotic.cx/chaotic-aur/x86_64

[cachyos]
Server = https://cdn77.cachyos.org/repo/x86_64/cachyos
Server = https://us.cachyos.org/repo/x86_64/cachyos

[extra]
Server = https://geo.mirror.pkgbuild.com/extra/os/x86_64
Server = https://mirror.rackspace.com/archlinux/extra/os/x86_64
PACMAN_EOF

                pacman -Sy --noconfirm --disable-download-timeout artix-keyring chaotic-keyring cachyos-keyring >/dev/null
                pacman-key --populate artix chaotic cachyos >/dev/null

                # Converte o container base Arch para Artix OpenRC (remove apenas pacotes
                # systemd efetivamente instalados, evitando falha atômica do pacman -Rdd)
                # e reinstala os pacotes do [system] que linkam contra libelogind/libudev.
                to_remove=()
                for p in systemd systemd-libs systemd-sysvcompat dbus-broker dbus-broker-units; do
                    pacman -Qq "$p" >/dev/null 2>&1 && to_remove+=("$p")
                done
                if ((${#to_remove[@]} > 0)); then
                    pacman -Rdd --noconfirm "${to_remove[@]}" >/dev/null
                fi
                pacman -Syuu --noconfirm --disable-download-timeout \
                    system/base system/pacman system/pam system/pambase \
                    system/libgpg-error system/libassuan system/gnupg system/gpgme \
                    system/util-linux system/util-linux-libs system/procps-ng \
                    system/dbus system/device-mapper system/libusb system/pciutils \
                    openrc udev libudev elogind libelogind elogind-openrc dbus-openrc \
                    base-devel sudo git namcap >/dev/null
                printf "\nOPTIONS+=(!debug)\n" >> /etc/makepkg.conf

                useradd -m builder
                echo "builder ALL=(ALL) NOPASSWD: ALL" > /etc/sudoers.d/builder
                chmod 0440 /etc/sudoers.d/builder

                mkdir -p /build
                cp -a "/repo/${PKG}" "/build/${PKG}"
                rm -rf "/build/${PKG}/src" "/build/${PKG}/pkg"
                chown -R builder:builder "/build/${PKG}"

                # Detecta flags de dependências e compila DENTRO do container como usuário builder
                # (nunca executar source PKGBUILD no host do runner).
                su builder -s /bin/bash -c '\''
                    set -euo pipefail
                    pkg="$1"
                    mode="$2"
                    cd "/build/${pkg}"
                    case "$mode" in
                        nodeps)
                            mpflags="-d"
                            ;;
                        syncdeps)
                            mpflags="-s"
                            ;;
                        auto)
                            mpflags="$(
                                CARCH="x86_64"
                                arch=()
                                depends=()
                                source ./PKGBUILD
                                if [ "${#arch[@]}" -eq 1 ] && [ "${arch[0]}" = "any" ]; then
                                    for dep in "${depends[@]}"; do
                                        case "$dep" in
                                            openrc|*-openrc|lsd-*)
                                                echo "-d"
                                                exit 0
                                                ;;
                                        esac
                                    done
                                fi
                                echo "-s"
                            )"
                            ;;
                        *)
                            echo "ERRO: BUILD_DEP_MODE inválido: ${mode}" >&2
                            exit 1
                            ;;
                    esac
                    echo "==> Executando makepkg -f ${mpflags} para ${pkg}..."
                    makepkg -f "$mpflags" --noconfirm --needed
                '\'' -- _ "$PKG" "$BUILD_DEP_MODE"

                shopt -s nullglob
                built_pkgs=("/build/${PKG}"/*.pkg.tar.zst)
                if [ "${#built_pkgs[@]}" -eq 0 ]; then
                    echo "ERRO: nenhum *.pkg.tar.zst gerado para ${PKG}" >&2
                    exit 1
                fi

                echo "==> Validando pacote(s) compilado(s) com namcap:"
                namcap_failed=0
                for artifact in "${built_pkgs[@]}"; do
                    echo "--- $(basename "$artifact") ---"
                    rc=0
                    out="$(namcap "$artifact" 2>&1)" || rc=$?
                    if [ "$rc" -ne 0 ]; then
                        [ -n "$out" ] && printf "%s\n" "$out"
                        echo "  [ERRO] namcap falhou com código de saída ${rc}" >&2
                        namcap_failed=1
                    elif [ -n "$out" ]; then
                        printf "%s\n" "$out"
                        if grep -q " E: " <<< "$out"; then
                            namcap_failed=1
                        elif [ "$STRICT" = "true" ] && grep -q " W: " <<< "$out"; then
                            namcap_failed=1
                        fi
                    else
                        echo "  [OK] sem problemas"
                    fi
                done
                exit "$namcap_failed"
            '; then
            log_ok "Build + namcap de ${pkg} concluído com sucesso"
        else
            log_err "Build de ${pkg} falhou"
            failed=1
        fi
    done

    return "$failed"
}

main() {
    while [ "$#" -gt 0 ]; do
        case "$1" in
            --strict)
                STRICT=true
                shift
                ;;
            --nodeps)
                BUILD_DEP_MODE="nodeps"
                shift
                ;;
            --syncdeps)
                BUILD_DEP_MODE="syncdeps"
                shift
                ;;
            --image)
                if [ "$#" -lt 2 ]; then
                    log_err "Faltou argumento para --image"
                    exit 2
                fi
                DOCKER_IMAGE="$2"
                shift 2
                ;;
            -h|--help)
                usage
                exit 0
                ;;
            -*)
                log_err "Opção desconhecida: $1"
                usage >&2
                exit 2
                ;;
            *)
                break
                ;;
        esac
    done

    if [ "$#" -eq 0 ]; then
        usage >&2
        exit 2
    fi

    local cmd="$1"
    shift

    case "$cmd" in
        lint)
            run_lint "$@"
            ;;
        namcap)
            run_namcap "$@"
            ;;
        shellcheck)
            run_shellcheck "$@"
            ;;
        checksums)
            run_checksums "$@"
            ;;
        updpkgsums)
            run_updpkgsums "$@"
            ;;
        container-lint)
            run_container_lint "$@"
            ;;
        build)
            run_build "$@"
            ;;
        *)
            log_err "Comando desconhecido: $cmd"
            usage >&2
            exit 2
            ;;
    esac
}

main "$@"
