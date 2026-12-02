# MySQL 8.4 with the library built from this checkout and a table of street names, for doc/Indexing.md.
# Build from the repository root with run.sh, which supplies the "data" build context.
FROM oraclelinux:8.10 AS build
RUN dnf install -y -q --enablerepo=ol8_codeready_builder gcc-c++ libstdc++-static make cmake mysql-devel \
    && dnf clean all
COPY CMakeLists.txt toolchain.cmake License.txt /src/
COPY src /src/src
COPY tests/CMakeLists.txt /src/tests/CMakeLists.txt
RUN cmake -S /src -B /build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
    && cmake --build /build --target damlev --parallel 4 \
    && cp "$(find /build -name libdamlev.so | head -n 1)" /libdamlev.so

FROM mysql:8.4
COPY --from=build /libdamlev.so /usr/lib64/mysql/plugin/libdamlev.so
COPY --from=data streets.txt /var/lib/mysql-files/streets.txt
COPY tools/length-index/init.sql /docker-entrypoint-initdb.d/10-init.sql
