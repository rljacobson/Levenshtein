#!/usr/bin/env bash
# Builds and installs the library from source the way doc/Building.md says, on a Linux system with the system's own
# MySQL or MariaDB packages, then checks every documented step against that server. Meant to run as root in a fresh
# container of the system, with a copy of the source tree as the current directory:
#
#   docker run --rm -v "$PWD":/src:ro IMAGE bash -c 'cp -r /src /w && cd /w && tests/server/linux_from_source.sh ninja'
#
# usage: tests/server/linux_from_source.sh ninja|make
# Supported systems: Ubuntu and Debian (apt), Oracle Linux, RHEL and their relatives (dnf).
set -euo pipefail

generator=${1:?usage: $0 ninja|make}
. /etc/os-release
echo "System: $PRETTY_NAME"

step() { echo; echo "== $*"; }

step "Install the compiler, CMake, $generator and the system's database server and headers"
if command -v apt-get >/dev/null; then
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -q
    case "$ID" in
        debian) db_packages=(mariadb-server libmariadb-dev-compat) ;;
        *) db_packages=(mysql-server libmysqlclient-dev) ;;
    esac
    apt-get install -y -q --no-install-recommends build-essential cmake ninja-build make git ca-certificates "${db_packages[@]}"
else
    dnf install -y -q dnf-plugins-core
    # Ninja is in the CodeReady Builder repository on Oracle Linux.
    dnf config-manager --set-enabled "ol${VERSION_ID%%.*}_codeready_builder" 2>/dev/null || dnf config-manager --set-enabled crb || true
    dnf install -y -q gcc-c++ make cmake ninja-build git mysql-devel mysql-server
fi

step "Start the database server"
if command -v mariadbd >/dev/null || [ -x /usr/sbin/mariadbd ]; then
    client=(mariadb -uroot)
    mkdir -p /run/mysqld && chown mysql:mysql /run/mysqld
    (mariadbd --user=mysql > /tmp/server.log 2>&1 &)
else
    client=(mysql -uroot)
    mkdir -p /run/mysqld /var/run/mysqld && chown mysql:mysql /run/mysqld /var/run/mysqld 2>/dev/null || true
    mysqld=$(command -v mysqld || echo /usr/sbin/mysqld)
    [ -x "$mysqld" ] || mysqld=/usr/libexec/mysqld
    # Oracle Linux gives mysqld a file capability, which a container may not grant, so mysqld cannot start there.
    # Copying the file drops the capability. This is only needed in a container.
    cp "$mysqld" /tmp/mysqld && mv -f /tmp/mysqld "$mysqld"
    # The apt package sets up the data directory when it is installed; the dnf package does not.
    if [ ! -d /var/lib/mysql/mysql ]; then "$mysqld" --initialize-insecure --user=mysql; fi
    ("$mysqld" --user=mysql > /tmp/server.log 2>&1 &)
fi
for i in $(seq 1 90); do
    if "${client[@]}" -e 'SELECT 1' >/dev/null 2>&1; then break; fi
    sleep 1
done
"${client[@]}" -N -e 'SELECT VERSION(), @@plugin_dir' || { tail -n 40 /tmp/server.log; exit 1; }

step "Compare the server's plugin directory with mysql_config's, as doc/Building.md says"
server_dir=$("${client[@]}" -N -B -e 'SELECT @@plugin_dir;')
server_dir=${server_dir%/}
config_dir=$(mysql_config --plugindir)
config_dir=${config_dir%/}
echo "server: $server_dir"
echo "mysql_config: $config_dir"
if [ "$server_dir" != "$config_dir" ]; then
    echo "They differ, so pass the server's directory to CMake, as doc/Building.md says."
    export CMAKE_EXTRA_ARGS="-DMYSQL_PLUGIN_DIR=$server_dir"
fi

step "Build and install with the $generator commands in doc/Building.md"
tests/server/run_documented_build.sh "$generator"
library=$(find build -name libdamlev.so -not -path '*/_deps/*' | head -n 1)
[ -n "$library" ] || { echo "the build did not produce libdamlev.so"; exit 1; }
echo "built: $library"

step "Check every documented step against the installed library"
tests/server/check_documented_steps.sh --local "$library" --installed -- "${client[@]}"
