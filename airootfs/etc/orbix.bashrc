# ORBIX terminali (Debian/Mint tarzi)
PS1='\[\e[1;32m\]\u@\h\[\e[0m\]:\[\e[1;34m\]\w\[\e[0m\]\$ '
alias ls='ls --color=auto' ll='ls -alF' la='ls -A' l='ls -CF' grep='grep --color=auto'
HISTCONTROL=ignoreboth
[ -r /usr/share/bash-completion/bash_completion ] && . /usr/share/bash-completion/bash_completion
complete -W 'update upgrade install remove autoremove search show list clean help' orb
complete -W 'update upgrade install remove autoremove search show list clean help' apt
command_not_found_handle(){ printf '%s: command not found\nTry: sudo apt install %s\n' "$1" "$1"; return 127; }
