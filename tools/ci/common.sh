# common.sh - functions shared by the scripts in tools/ci/; sourced, not run.
#
# The caller sets LOG_TAG. Downloads have a time limit and at most three attempts;
# nothing else is ever repeated.

# One attempt to download packages may take this long (seconds)
DOWNLOAD_LIMIT=${KSCOPE_CI_DOWNLOAD_LIMIT:-900}

log() {
	echo "[$LOG_TAG] $*"
}

die() {
	log "ERROR: $*" >&2
	exit 1
}

# Sets OS_ID, OS_VERSION, PKG (apt, dnf or zypper) and PACKAGING, the directory in
# packaging/ for this system; stops on an unknown system.
detect_system() {
	[ -r /etc/os-release ] || die "no /etc/os-release: unknown system"
	OS_ID=$(. /etc/os-release && echo "${ID:-}")
	OS_VERSION=$(. /etc/os-release && echo "${VERSION_ID:-}")
	case "$OS_ID" in
	debian | ubuntu)
		PKG=apt
		PACKAGING=debian
		export DEBIAN_FRONTEND=noninteractive
		;;
	fedora | rosa)
		PKG=dnf
		PACKAGING=$OS_ID
		;;
	opensuse-leap)
		PKG=zypper
		PACKAGING=opensuse
		;;
	*)
		die "unknown system: ID=$OS_ID VERSION_ID=$OS_VERSION (known: debian, ubuntu," \
			"fedora, opensuse-leap, rosa)"
		;;
	esac
	log "system $OS_ID $OS_VERSION, packages with $PKG, files in packaging/$PACKAGING"
}

# Runs a command that only downloads: at most three attempts, each with a time limit.
download() {
	local try
	for try in 1 2 3; do
		log "download, attempt $try of 3: $*"
		if timeout "$DOWNLOAD_LIMIT" "$@"; then
			return 0
		fi
		log "download attempt $try failed"
	done
	die "download failed: $*"
}

# Reads the package lists. The openh264 repositories are switched off: KScope does not
# need them, and their servers are often slow or not reachable.
# On ROSA, cscope is in the repository "contrib". The image has only the package files of
# "main" enabled, in dnf.conf and without a check of the signatures; the signed
# repositories in /etc/yum.repos.d replace them.
update_package_lists() {
	case "$PKG" in
	apt)
		download apt-get update -o Acquire::http::Timeout=30 -o APT::Update::Error-Mode=any
		;;
	dnf)
		DNF=(dnf -y --setopt=timeout=30)
		if [ "$OS_ID" = rosa ]; then
			DNF+=(--setopt=reposdir=/etc/yum.repos.d "--disablerepo=rosa13_main_*"
				"--disablerepo=*-i686-*")
			install_packages required rosa-repos-contrib
		else
			DNF+=(--setopt=fedora-cisco-openh264.enabled=0)
		fi
		download "${DNF[@]}" makecache
		;;
	zypper)
		# All the repositories come from a service; its first refresh creates them
		download zypper --non-interactive --gpg-auto-import-keys refresh
		zypper --non-interactive modifyrepo --disable openSUSE:repo-openh264
		;;
	esac
}

# Installs packages: names, or a file with a slash in its path.
# $1: "recommended" to install the recommended packages, too, or "required"
install_packages() {
	local weak=$1
	shift
	local -a opt
	case "$PKG" in
	apt)
		opt=(-y -o Acquire::http::Timeout=30)
		if [ "$weak" = recommended ]; then
			opt+=(--install-recommends)
		else
			opt+=(--no-install-recommends)
		fi
		download apt-get install "${opt[@]}" --download-only "$@"
		apt-get install "${opt[@]}" "$@"
		;;
	dnf)
		if [ "$weak" = recommended ]; then
			opt=(--setopt=install_weak_deps=True)
		else
			opt=(--setopt=install_weak_deps=False)
		fi
		download "${DNF[@]}" install "${opt[@]}" --downloadonly "$@"
		"${DNF[@]}" install "${opt[@]}" "$@"
		;;
	zypper)
		if [ "$weak" = recommended ]; then
			opt=(--recommends)
		else
			opt=(--no-recommends)
		fi
		# Only a package file of our own has no signature
		case "$1" in
		*/*)
			opt+=(--allow-unsigned-rpm)
			;;
		esac
		download zypper --non-interactive install "${opt[@]}" --download-only "$@"
		zypper --non-interactive install "${opt[@]}" "$@"
		;;
	esac
}
