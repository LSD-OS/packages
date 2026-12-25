# Shared LSD_OS Zsh aliases, helpers, and plugins

# Modern CLI direct replacements
command -v bat >/dev/null 2>&1 && alias cat="bat"
command -v btop >/dev/null 2>&1 && alias top="btop"
command -v duf >/dev/null 2>&1 && alias df="duf"
if command -v zoxide >/dev/null 2>&1; then
  eval "$(zoxide init zsh)"
  alias cd="z"
fi

# Useful system aliases & helpers
alias c="clear"
alias make="make -j$(nproc)"
alias ninja="ninja -j$(nproc)"
alias update="sudo pacman -Syu"
alias rmpkg="sudo pacman -Rsn"
alias cleanch="sudo pacman -Scc"
cleanup() {
  local -a orphans
  orphans=(${(f)"$(pacman -Qtdq 2>/dev/null)"})
  if (( ${#orphans[@]} == 0 )); then
    echo "No orphan packages to remove."
    return 0
  fi
  sudo pacman -Rsn "${orphans[@]}"
}

# Zsh plugins (order: autosuggestions -> syntax-highlighting -> history-substring-search)
[[ -f /usr/share/zsh/plugins/zsh-autosuggestions/zsh-autosuggestions.zsh ]] && source /usr/share/zsh/plugins/zsh-autosuggestions/zsh-autosuggestions.zsh
[[ -f /usr/share/zsh/plugins/zsh-syntax-highlighting/zsh-syntax-highlighting.zsh ]] && source /usr/share/zsh/plugins/zsh-syntax-highlighting/zsh-syntax-highlighting.zsh
if [[ -f /usr/share/zsh/plugins/zsh-history-substring-search/zsh-history-substring-search.zsh ]]; then
  source /usr/share/zsh/plugins/zsh-history-substring-search/zsh-history-substring-search.zsh
  bindkey '^[[A' history-substring-search-up
  bindkey '^[[B' history-substring-search-down
  [[ -n "${terminfo[kcuu1]:-}" ]] && bindkey "${terminfo[kcuu1]}" history-substring-search-up
  [[ -n "${terminfo[kcud1]:-}" ]] && bindkey "${terminfo[kcud1]}" history-substring-search-down
fi
