# Contributing to Object Store

First off, thank you for considering contributing to Object Store! It's people like you that make this project better.

## Table of Contents

- [Code of Conduct](#code-of-conduct)
- [How Can I Contribute?](#how-can-i-contribute)
  - [Reporting Bugs](#reporting-bugs)
  - [Suggesting Enhancements](#suggesting-enhancements)
  - [Pull Requests](#pull-requests)
- [Development Setup](#development-setup)
- [Coding Guidelines](#coding-guidelines)
- [Testing Guidelines](#testing-guidelines)
- [Commit Message Guidelines](#commit-message-guidelines)

## Code of Conduct

This project and everyone participating in it is governed by basic principles of respect and professionalism. By participating, you are expected to uphold this code. Please report unacceptable behavior by opening an issue.

## How Can I Contribute?

### Reporting Bugs

Before creating bug reports, please check existing issues to avoid duplicates. When you create a bug report, include as many details as possible:

- **Use a clear and descriptive title**
- **Describe the exact steps to reproduce the problem**
- **Provide specific examples** (code snippets, test cases)
- **Describe the behavior you observed** and what you expected
- **Include system information**: OS, compiler version, etc.
- **If possible, include logs** from the server or client

**Example bug report:**

```markdown
**Title:** Server crashes when client sends malformed STORE command

**Steps to Reproduce:**
1. Start server with `./server`
2. Run client with command: `./client test 1`
3. Modify client code to send invalid length parameter
4. Observe server crash

**Expected Behavior:** Server should send "KO" response and continue running

**Actual Behavior:** Server segfaults

**Environment:**
- OS: Ubuntu 22.04
- GCC: 11.3.0
- Valgrind output: [attach here]
```

### Suggesting Enhancements

Enhancement suggestions are tracked as GitHub issues. When creating an enhancement suggestion:

- **Use a clear and descriptive title**
- **Provide a step-by-step description** of the suggested enhancement
- **Explain why this enhancement would be useful**
- **List similar features** in other projects if applicable

**Areas for enhancement:**

- Performance improvements
- Additional protocol features (e.g., LIST, RENAME)
- Network socket support (TCP/IP)
- Authentication/authorization
- Object metadata and versioning
- Compression support
- Language bindings (Python, Go, etc.)

### Pull Requests

1. **Fork the repository** and create your branch from `main`
2. **Follow the coding guidelines** (see below)
3. **Add tests** if you've added functionality
4. **Update documentation** (README.md, code comments)
5. **Ensure the test suite passes** (`make test`)
6. **Check for memory leaks** with Valgrind
7. **Write a clear commit message** (see guidelines below)

**Pull Request Process:**

1. Update the README.md with details of changes if applicable
2. The PR will be merged once you have approval from a maintainer
3. If changes are requested, make them and push to your branch

## Development Setup

### Prerequisites

- GCC compiler (C99 compatible)
- Make
- POSIX-compliant operating system (Linux, macOS, BSD)
- Valgrind (recommended for testing)
- GDB (for debugging)

### Building

```bash
# Clone your fork
git clone https://github.com/YOUR_USERNAME/objectStoreSOL.git
cd objectStoreSOL

# Build the project
make all

# Run tests
make test

# Clean build artifacts
make clean
```

### Testing Your Changes

```bash
# Build with debug symbols
make clean
make all

# Run automated tests
make test

# Check for memory leaks
valgrind --leak-check=full --show-leak-kinds=all ./server &
SERVER_PID=$!
./client testclient 1
./client testclient 2
./client testclient 3
killall -SIGINT server
wait $SERVER_PID

# Run with thread sanitizer (requires recompilation)
# Edit Makefile to add -fsanitize=thread instead of -fsanitize=address
```

## Coding Guidelines

### C Style Guide

This project follows these conventions:

**Naming:**
- Functions: `camelCase` or `snake_case` (be consistent within a file)
- Variables: `camelCase` or `snake_case`
- Constants/Macros: `UPPER_CASE`
- Types: `PascalCase` or `lower_case_t`

**Formatting:**
- Indentation: 2 spaces (no tabs)
- Line length: Try to keep under 80 characters when reasonable
- Braces: K&R style (opening brace on same line for functions)

**Code Quality:**
```c
// GOOD: Clear variable names, error checking
int connectToServer(const char* serverName) {
  assert(serverName != NULL);

  int sockfd;
  SYSCALL(sockfd, socket(AF_UNIX, SOCK_STREAM, 0), "socket creation failed");

  // ... rest of implementation

  return sockfd;
}

// BAD: Poor naming, no error checking
int f(char* n) {
  int s = socket(AF_UNIX, SOCK_STREAM, 0);
  return s;
}
```

**Documentation:**
- Add header comments to all functions explaining purpose, parameters, return values
- Document complex algorithms or non-obvious code
- Use `/** ... */` style for documentation comments
- Follow existing patterns in the codebase

**Example:**
```c
/**
 * @brief Parse command string and return hash value
 *
 * Uses djb2 hash algorithm to convert command strings into integer
 * values suitable for switch statements.
 *
 * @param cmd Command string (e.g., "REGISTER", "STORE")
 * @return Hash value of command string
 */
int parseCmd(const char* cmd) {
  assert(cmd != NULL);
  // ... implementation
}
```

### POSIX Compliance

- Prefer POSIX-standard functions over platform-specific ones
- Document any non-portable code
- Test on multiple platforms if possible (Linux, macOS, BSD)

### Error Handling

- Always check return values from system calls
- Use the `SYSCALL` and `CHECKNULL` macros consistently
- Provide meaningful error messages
- Clean up resources (free memory, close file descriptors) on error paths

## Testing Guidelines

### Writing Tests

When adding new functionality, include tests:

1. **Unit tests**: Test individual functions in isolation
2. **Integration tests**: Test client-server interaction
3. **Stress tests**: Test with many concurrent clients
4. **Error cases**: Test invalid inputs and error handling

### Test Client Modifications

If modifying the test client (`client.c`), ensure:
- All three test modes still work (store, retrieve, delete)
- Output format is preserved (for `testsum.sh` compatibility)
- No memory leaks (check with Valgrind)

### Adding New Tests

Add test scripts to the repository:
```bash
# Example: test_new_feature.sh
#!/bin/bash
./server &
SERVER_PID=$!
sleep 1

# Your test commands here
./client alice 1
# ... more tests

killall -SIGINT server
wait $SERVER_PID

echo "Test passed!"
```

## Commit Message Guidelines

Use clear, descriptive commit messages:

### Format

```
<type>: <subject>

<body>

<footer>
```

### Type

- `feat`: New feature
- `fix`: Bug fix
- `docs`: Documentation changes
- `style`: Code formatting (no functional changes)
- `refactor`: Code restructuring (no functional changes)
- `test`: Adding or updating tests
- `chore`: Build process, dependencies, etc.

### Examples

**Good commit messages:**
```
feat: Add support for object metadata in STORE command

Extends the protocol to include optional metadata (timestamp, tags)
in STORE requests. Server stores metadata alongside object data.

Closes #42
```

```
fix: Prevent race condition in client hash table

Adds mutex protection around hash table operations in request.c
to prevent concurrent access issues when multiple clients connect.

Fixes #87
```

**Bad commit messages:**
```
fixed stuff
```

```
changes
```

## Questions?

Feel free to open an issue with the "question" label if you have any questions about contributing.

## Recognition

Contributors will be recognized in the project README. Thank you for your contributions!

---

**Happy coding!** 🚀
