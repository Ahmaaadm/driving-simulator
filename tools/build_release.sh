#!/usr/bin/env bash
# Builds the shareable game: compiles the C++ (release), exports it with Godot and packs it.
# Then it resets your saved settings so the build starts like a first launch (the about card,
# the tutorial, the default car and song). The old settings are backed up first; your music
# folder is never touched.
#   tools/build_release.sh                  Linux
#   tools/build_release.sh windows          Windows (needs: sudo pacman -S mingw-w64-gcc)
#   tools/build_release.sh --keep-settings  build without resetting
#   tools/build_release.sh --restore        put back the settings from before the last reset
# Output: builds/DrivingSimulator-Linux.tar.gz or builds/DrivingSimulator-Windows.zip
set -euo pipefail
cd "$(dirname "$0")/.."

user_dir="$HOME/.local/share/godot/app_userdata/Driving Simulator"
backup_dir="builds/settings-backups"

if [ "${1:-}" = "--restore" ]; then
	last=$(ls -t "$backup_dir"/settings-*.cfg 2>/dev/null | head -1 || true)
	if [ -z "$last" ]; then
		echo "No settings backup in $backup_dir" >&2
		exit 1
	fi
	cp "$last" "$user_dir/settings.cfg"
	echo "Restored your settings from $last"
	exit 0
fi

keep_settings=no
platform=linux
for arg in "$@"; do
	case "$arg" in
		--keep-settings) keep_settings=yes ;;
		linux | windows) platform="$arg" ;;
		*)
			echo "Usage: $0 [linux|windows] [--keep-settings] | --restore" >&2
			exit 1
			;;
	esac
done
case "$platform" in
	linux)
		.venv/bin/scons -j"$(nproc)" target=template_release optimize=speed
		mkdir -p builds/linux
		rm -f builds/linux/*
		godot --headless --path game --export-release "Linux" ../builds/linux/DrivingSimulator.x86_64
		rm -f builds/DrivingSimulator-Linux.tar.gz
		tar -czf builds/DrivingSimulator-Linux.tar.gz -C builds linux
		out=builds/DrivingSimulator-Linux.tar.gz
		;;
	windows)
		.venv/bin/scons -j"$(nproc)" platform=windows target=template_release optimize=speed use_mingw=yes
		mkdir -p builds/windows
		rm -f builds/windows/*
		godot --headless --path game --export-release "Windows" ../builds/windows/DrivingSimulator.exe
		rm -f builds/DrivingSimulator-Windows.zip
		(cd builds && python3 -c "import shutil; shutil.make_archive('DrivingSimulator-Windows', 'zip', '.', 'windows')")
		out=builds/DrivingSimulator-Windows.zip
		;;
esac

# A first launch again: back up the settings, then remove them (music and caches stay).
if [ "$keep_settings" = no ] && [ -f "$user_dir/settings.cfg" ]; then
	mkdir -p "$backup_dir"
	saved="$backup_dir/settings-$(date +%Y%m%d-%H%M%S).cfg"
	cp "$user_dir/settings.cfg" "$saved"
	rm "$user_dir/settings.cfg"
	echo "Settings reset for a first launch (backup: $saved; undo with: $0 --restore)"
fi

echo
echo "Done: $out ($(du -h "$out" | cut -f1) packed, $(du -sh "builds/$platform" | cut -f1) unpacked)"
