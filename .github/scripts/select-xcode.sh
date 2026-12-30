#!/usr/bin/env bash
# Selects the newest released Xcode on the image. Betas are skipped. Images keep a
# release candidate's name after Apple publishes that very build, so a candidate is
# accepted once Apple's release feed lists its version and build without a suffix.
set -euo pipefail
feed=""
xcode=""
for candidate in $(ls -d /Applications/Xcode_*.app | grep -E '/Xcode_[0-9]+(\.[0-9]+)*\.app$' | sort -V); do
  target=$(cd "$candidate" && pwd -P)
  case "$(basename "$target")" in
    *[Bb]eta*) continue ;;
    *[Rr]elease_[Cc]andidate*|*_RC*)
      version=$(plutil -extract CFBundleShortVersionString raw "$target/Contents/version.plist")
      build=$(plutil -extract ProductBuildVersion raw "$target/Contents/version.plist")
      [ -n "$feed" ] || feed=$(curl -fsSL --retry 3 --max-time 30 \
        https://developer.apple.com/news/releases/rss/releases.rss || echo unavailable)
      case "$feed" in
        *"<title>Xcode $version ($build)</title>"*) ;;
        *) continue ;;
      esac ;;
  esac
  xcode=$target
done
[ -n "$xcode" ] || { echo "::error::no released Xcode found"; exit 1; }
sudo xcode-select -s "$xcode"
echo "macOS $(sw_vers -productVersion) | $(xcodebuild -version | tr '\n' ' ')| $(clang++ --version | head -1)"
