
# Building From Source

If you have downloaded a binary, skip to the installation section.

## Requirements

* MySQL version 8.0 or greater. Or not. I'm not sure. That's just what I used.
* The headers for your version of MySQL.
* CMake 3.14 or newer.
* A C++ compiler that supports C++17.

## Preparation for Use

### Acquiring prebuilt binaries

This is probably the easiest and fastest way to get going. Get pre-built binaries on [the Releases page](https://github.com/rljacobson/Levenshtein/releases). There are pre-built binaries for Linux, macOS, and Windows. Download the archive for your platform, unpack it, and put the library file in it (`libdamlev.so`, `libdamlev.dylib` or `libdamlev.dll`) in your MySQL `plugins` directory. Then procede to the [Installation](#installation) section.

### Configuration

You can set the following options on the CMake command line, for example `cmake -DBUFFER_SIZE=8192 -DBAD_MAX_POLICY=RETURN_NULL_ON_BAD_MAX ..`.

| Option | Description                                                                                                                | Values (Default) |
|:-----:|:---------------------------------------------------------------------------------------------------------------------------|:-----|
| `BUFFER_SIZE` | Size of allocated buffer. This effectively limits the size of the strings you are able to compare. (See note below.)       | Number of `int`s, from 2 to 16384 (`4096`, which is 16KB) |
| `BUFFER_EXCEEDED_POLICY` | Policy for handling strings that require a buffer size greater than the allocated buffer. (See note below.)                | `TRUNCATE_ON_BUFFER_EXCEEDED` (default)<br>`RETURN_ZERO_ON_BUFFER_EXCEEDED`<br>`RETURN_NULL_ON_BUFFER_EXCEEDED` |
| `BAD_MAX_POLICY` | The behavior if the user provides a negative maximum edit distance.                                                        | `RETURN_ZERO_ON_BAD_MAX` (default)<br>`RETURN_NULL_ON_BAD_MAX` |

*Notes on buffer size.*

`BUFFER_SIZE` counts `int`s, not bytes, so each buffer takes four times as many bytes as `BUFFER_SIZE` (16KB by default). For a single-row buffer, the size of the buffer required is the length of the longer string plus 1. There is a hard max of 16384 (`int`s). This is the wrong tool for the job if you are using it for strings that large.

The algorithms that count transpositions (the `_t` functions) keep two rows, so they can hold strings of up to half the buffer size minus one (2047 characters by default); the others can hold strings of up to the buffer size minus one. A longer string is handled according to the Insufficient Buffer Size Policy:

- `TRUNCATE_ON_BUFFER_EXCEEDED`: both strings are cut to the longest length that fits, and the result is for those prefixes. Two long strings that differ only after that length therefore have distance 0 (similarity 1.0), as if they were identical.
- `RETURN_ZERO_ON_BUFFER_EXCEEDED`: the function returns 0. Note that for the edit distance functions 0 means the strings are identical.
- `RETURN_NULL_ON_BUFFER_EXCEEDED`: the function returns `NULL`.

### Building from Docker

The Docker configuration is set up to persist the `build` directory. When you run the Docker container, the `.so` file will be generated in this directory. It's crucial to ensure that the chip architecture of your Docker environment matches your host machine to ensure compatibility with the `.so` file.

#### Steps to Build:

1. **Build and Start Docker Container**:
   Run the following command to build and start the Docker container. This command also triggers the building process of the `.so` file:

   ```bash
   docker compose up --build
   ```

2. **Monitor the Output**:
   You may see some warning messages during the build process, typically related to type mismatches or other non-critical issues.

3. **Build Completion**:
   The container configures the project with CMake and then runs `make`, which builds the library and the test and benchmark programs (CMake downloads GoogleTest for the tests). The build is complete when the output reaches a line beginning `[100%] Built target`. The container keeps running after that; stop it with `Ctrl+C` or `docker compose down`.

4. **Check the `build` Directory**:
   After the build is complete, the `.so` file can be found at `build/src/libdamlev.so` on your host machine.

#### Notes:
- The `docker compose up --build` command both builds the Docker image and starts the container as per the `compose.yaml` file.
- The build process executes inside the Docker container, but thanks to the configured volume mount, the output `.so` file is accessible on your host machine.
- Ensure compatibility between the Docker environment and your host machine, especially in terms of architecture (e.g., x86_64, ARM), for the `.so` file to function correctly.
- If you're not familiar with docker ask your favorite ChatBot


### Building from source

The preferred CMake build process with `ninja`:

```bash
$ mkdir build
$ cd build
$ cmake .. -G Ninja 
$ ninja damlev
$ ninja install
```

Alternatively, you can use the usual CMake build process with `make`:

```bash
$ mkdir build
$ cd build
$ cmake .. 
$ make damlev
$ make install
```

 - This will build the shared library `libdamlev.so` (`.dll` on Windows, `.dylib` on macOS).
 - You might need `sudo` for the installation step: `sudo ninja install` / `sudo make install`.
 - The install step copies the library to the directory that `mysql_config --plugindir` reports. **Check that it is
   the directory your server loads plugins from**, which the server itself reports with `SELECT @@plugin_dir;`. On
   MariaDB they usually differ: on Debian and Ubuntu, `mysql_config` (from `libmariadb-dev-compat`) reports the
   client library's plugin directory, such as `/usr/lib/x86_64-linux-gnu/libmariadb3/plugin`, while the server
   loads from `/usr/lib/mysql/plugin`. If they differ, give CMake the server's directory:
   `cmake .. -DMYSQL_PLUGIN_DIR=/usr/lib/mysql/plugin`.
 - The install step builds every target first, including the tests, so it downloads GoogleTest and needs `git` and
   a network connection.
 - Use plain `ninja` (or `make`) instead of `ninja damlev` (respectively `make damlev`) to make all targets, which includes benchmarks, unit tests, and diagnostic code. Most users won't want this.

#### Building on Windows

With Visual Studio and MySQL installed, from a command prompt in the source directory:

```
> cmake -S . -B build
> cmake --build build --config Release --target damlev
> cmake --install build --config Release
```

 - This builds `libdamlev.dll` and copies it to the MySQL plugin directory. Run the install step from an Administrator prompt if MySQL is under `C:\Program Files`.
 - There is no `mysql_config` on Windows, so CMake looks for MySQL in `C:\Program Files\MySQL\MySQL Server *`. If yours is somewhere else, pass `MYSQL_INCLUDE` and `MYSQL_PLUGIN_DIR` as shown below.

#### Troubleshooting the build

You can pass in `MYSQL_INCLUDE` and `MYSQL_PLUGIN_DIR` to tell CMake where to find `mysql.h` and where to install the plugin respectively. This is particularly helpful on Windows machines, which tend not to have `mysql_config` in the `PATH`:

```bash
$ cmake -DMYSQL_INCLUDE="C:\Program Files\MySQL\MySQL Server 8.0\include" -DMYSQL_PLUGIN_DIR="C:\Program Files\MySQL\MySQL Server 8.0\lib\plugin" .. 
```

1. The build script tries to find the required header files with `mysql_config --include`.
   Otherwise, it takes a wild guess. Check to see if `mysql_config --plugindir` works on your command
   line.
2. As in #1, the install script tries to find the `plugins` directory with
   `mysql_config --plugindir`. See if that works on the command line.

# Installation

## Install the binary

After building (or downloading a prebuilt binary), install the shared library `libdamlev.so` to the `plugins` directory of your MySQL
installation. If you have built the library from source, installation is done automatically with the command: 

```bash
$ ninja install # or make install
```

If you have downloaded a prebuilt binary, you will need to put it in your MySQL `plugins` directory. Ask the server
for that directory; this works for MySQL and MariaDB on every system:

```sql
SELECT @@plugin_dir;
```

`mysql_config --plugindir` also prints a directory, but on MariaDB it is often the client library's, not the
server's (see the notes under [Building from source](#building-from-source)).

## Register the plugin with MySQL

You will need elevated privileges to register the plugin. Start the MySQL command line tool:

```bash
$ mysql -u root
```

Enter your MySQL root user password to log in as root. Then follow the "usual" instructions for
installing a compiled UDF. Note that the names are case sensitive. Change out `.so` for `.dll` if you are on Windows and `.dylib` if you are on macOS.

```sql
CREATE FUNCTION edit_dist RETURNS INTEGER SONAME 'libdamlev.so';
CREATE FUNCTION edit_dist_t RETURNS INTEGER SONAME 'libdamlev.so';
CREATE FUNCTION bounded_edit_dist RETURNS INTEGER SONAME 'libdamlev.so';
CREATE FUNCTION bounded_edit_dist_t RETURNS INTEGER SONAME 'libdamlev.so';
CREATE FUNCTION min_edit_dist RETURNS INTEGER SONAME 'libdamlev.so';
CREATE FUNCTION min_edit_dist_t RETURNS INTEGER SONAME 'libdamlev.so';
CREATE FUNCTION similarity_t RETURNS REAL SONAME 'libdamlev.so';
CREATE FUNCTION min_similarity_t RETURNS REAL SONAME 'libdamlev.so';
```

## Updating to a new version

MySQL keeps a library loaded for as long as any function from it is registered. If you replace the file and re-register the functions one at a time, MySQL goes on using the old library.

To update:

1. Drop **all** of the functions (see [Uninstallation](#uninstallation)).
2. Replace the library file in the plugin directory.
3. Register the functions again.

# Uninstallation

To uninstall, unregister the UDF functions from within MySQL and delete the binary plugin.

You will need elevated privileges. Start the MySQL commandline tool:

```bash
$ mysql -u root
```

Then execute the following to deregister the functions:

```sql
DROP FUNCTION edit_dist;
DROP FUNCTION edit_dist_t;
DROP FUNCTION bounded_edit_dist;
DROP FUNCTION bounded_edit_dist_t;
DROP FUNCTION min_edit_dist;
DROP FUNCTION min_edit_dist_t;
DROP FUNCTION similarity_t;
DROP FUNCTION min_similarity_t;
```

Now remove the library file from the `plugins` directory:

```bash
$ rm /path/to/plugin/dir/libdamlev.so
```

You can ask the server for the plugin directory:

```sql
SELECT @@plugin_dir;
```
