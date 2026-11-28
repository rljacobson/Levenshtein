# Use Ubuntu 22.04 (Jammy) as the base image
FROM ubuntu:jammy

# Install what is needed to build the library and the tests:
#   build-essential     gcc, g++ and make
#   cmake               build system
#   git                 CMake uses it to fetch GoogleTest for the tests
#   ca-certificates     lets git fetch over HTTPS
#   libmysqlclient-dev  mysql.h and mysql_config
#   gdb                 debugging, e.g. from an IDE that uses this image as its toolchain
RUN apt-get update && apt-get upgrade -y && apt-get install -y --no-install-recommends \
    build-essential \
    cmake \
    git \
    ca-certificates \
    libmysqlclient-dev \
    gdb \
    && rm -rf /var/lib/apt/lists/*

# Default command or entry point for the container
CMD ["bash"]
