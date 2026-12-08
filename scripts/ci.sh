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

resolve_packages() {
    local -n _out="$1"
    shift
    _out=()

    if [ "$#" -gt 0 ]; then
        local pkg
        for pkg in "$@"; do
            pkg="${pkg%/}"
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
    local pkg output
    for pkg in "${pkgs[@]}"; do
        output="$(namcap "${REPO_ROOT}/${pkg}/PKGBUILD" 2>&1 || true)"
        if [ -n "$output" ]; then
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
                "#!/"*sh*)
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
        source=()
        sha256sums=()
        b2sums=()
        sha512sums=()
        md5sums=()

        # shellcheck disable=SC1091
        source "${pkg_dir}/PKGBUILD"

        if [ "${#source[@]}" -eq 0 ]; then
            exit 0
        fi

        local algo="" sum_cmd=""
        local -a sums=()
        if [ "${#sha256sums[@]}" -gt 0 ]; then
            algo="sha256sums"; sum_cmd="sha256sum"; sums=("${sha256sums[@]}")
        elif [ "${#b2sums[@]}" -gt 0 ]; then
            algo="b2sums"; sum_cmd="b2sum"; sums=("${b2sums[@]}")
        elif [ "${#sha512sums[@]}" -gt 0 ]; then
            algo="sha512sums"; sum_cmd="sha512sum"; sums=("${sha512sums[@]}")
        elif [ "${#md5sums[@]}" -gt 0 ]; then
            algo="md5sums"; sum_cmd="md5sum"; sums=("${md5sums[@]}")
        else
            echo "  [ERRO] ${pkg}/PKGBUILD: source=() definido sem array de checksums" >&2
            exit 1
        fi

        if [ "${#sums[@]}" -ne "${#source[@]}" ]; then
            echo "  [ERRO] ${pkg}/PKGBUILD: ${algo} (${#sums[@]}) diverge de source (${#source[@]})" >&2
            exit 1
        fi

        local failed=0 i entry uri expected actual
        for i in "${!source[@]}"; do
            entry="${source[$i]}"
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
                failed=1
                continue
            fi

            if [ "$expected" = "SKIP" ]; then
                echo "  [ERRO] ${pkg}/PKGBUILD: arquivo local '${uri}' usa 'SKIP' (rode './scripts/ci.sh updpkgsums ${pkg}')" >&2
                failed=1
                continue
            fi

            actual="$("$sum_cmd" "${pkg_dir}/${uri}" | awk '{print $1}')"
            if [ "$actual" != "$expected" ]; then
                echo "  [ERRO] ${pkg}/PKGBUILD: checksum inválido para '${uri}' (${algo})" >&2
                echo "         esperado: ${expected}" >&2
                echo "         atual:    ${actual}" >&2
                echo "         rode './scripts/ci.sh updpkgsums ${pkg}' para atualizar" >&2
                failed=1
            fi
        done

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
        source=()
        # shellcheck disable=SC1091
        source "${pkg_dir}/PKGBUILD"
        local entry uri
        for entry in "${source[@]}"; do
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

detect_makepkg_flags() {
    local pkg_dir="$1"
    case "$BUILD_DEP_MODE" in
        nodeps)
            echo "-d"
            return 0
            ;;
        syncdeps)
            echo "-s"
            return 0
            ;;
    esac

    # Modo auto: pacotes arch=('any') que dependem da stack OpenRC/Artix usam -d
    # porque o container Arch base usa systemd e conflita com pacotes openrc.
    (
        arch=()
        depends=()
        # shellcheck disable=SC1091
        source "${pkg_dir}/PKGBUILD"

        if [ "${#arch[@]}" -eq 1 ] && [ "${arch[0]}" = "any" ]; then
            local dep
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
    )
}

run_build() {
    require_cmd docker
    if [ "$#" -eq 0 ]; then
        log_err "Informe ao menos um pacote para compilar (ex: ./scripts/ci.sh build lsd-settings)"
        return 1
    fi

    local -a pkgs=()
    resolve_packages pkgs "$@"

    local failed=0 pkg mpflags
    for pkg in "${pkgs[@]}"; do
        mpflags="$(detect_makepkg_flags "${REPO_ROOT}/${pkg}")"
        log_section "build em container limpo: ${pkg} (makepkg ${mpflags}, imagem ${DOCKER_IMAGE})"

        if docker run --rm \
            -e PKG="$pkg" \
            -e MPFLAGS="$mpflags" \
            -e STRICT="$STRICT" \
            -v "${REPO_ROOT}:/repo:ro" \
            "$DOCKER_IMAGE" \
            bash -euc '
                pacman-key --init >/dev/null 2>&1 || true
                pacman -Sy --noconfirm archlinux-keyring >/dev/null
                printf "\n[system]\nServer = https://mirrors.dotsrc.org/artix-linux/repos/system/os/x86_64\nServer = https://mirror.pascalpuffke.de/artix-linux/system/os/x86_64\nSigLevel = Never\n" >> /etc/pacman.conf
                printf "\n[world]\nServer = https://mirrors.dotsrc.org/artix-linux/repos/world/os/x86_64\nServer = https://mirror.pascalpuffke.de/artix-linux/world/os/x86_64\nSigLevel = Never\n" >> /etc/pacman.conf
                printf "\n[galaxy]\nServer = https://mirrors.dotsrc.org/artix-linux/repos/galaxy/os/x86_64\nServer = https://mirror.pascalpuffke.de/artix-linux/galaxy/os/x86_64\nSigLevel = Never\n" >> /etc/pacman.conf
                printf "\n[chaotic-aur]\nServer = https://cdn-mirror.chaotic.cx/chaotic-aur/x86_64\nServer = https://geo-mirror.chaotic.cx/chaotic-aur/x86_64\nSigLevel = Never\n" >> /etc/pacman.conf
                printf "\n[cachyos]\nServer = https://cdn77.cachyos.org/repo/x86_64/cachyos\nServer = https://us.cachyos.org/repo/x86_64/cachyos\nSigLevel = Never\n" >> /etc/pacman.conf

                pacman -Syyu --noconfirm base-devel sudo git namcap >/dev/null
                useradd -m builder
                echo "builder ALL=(ALL) NOPASSWD: ALL" > /etc/sudoers.d/builder

                mkdir -p /build
                cp -a "/repo/${PKG}" "/build/${PKG}"
                rm -rf "/build/${PKG}/src" "/build/${PKG}/pkg"
                chown -R builder:builder "/build/${PKG}"

                su builder -c "cd \"/build/${PKG}\" && makepkg -f ${MPFLAGS} --noconfirm --needed"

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
                    out="$(namcap "$artifact" 2>&1 || true)"
                    if [ -n "$out" ]; then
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
