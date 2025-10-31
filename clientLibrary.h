/**
 * @file clientLibrary.h
 * @brief Object Store Client Library API
 *
 * This library provides a simple API for applications to interact with the
 * Object Store server. It handles socket communication, protocol formatting,
 * and error handling transparently.
 *
 * @author Gennaro Baratta
 * @date 2018/19
 */

#if !defined(_CLIENTLIB_H_)
#define _CLIENTLIB_H_

#include <communication.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/**
 * @brief Connect to the object store and register client
 *
 * Establishes a connection to the object store server via Unix socket and
 * registers the client with the given name. Must be called before any other
 * library functions.
 *
 * @param name Unique client identifier (must be valid POSIX filename)
 * @return 0 on success, -1 on failure
 */
int os_connect(char* name);

/**
 * @brief Store a binary object in the object store
 *
 * Sends a STORE request to save the data block with the specified name.
 * The name must be unique within this client's namespace.
 *
 * @param name Object name (unique within client namespace)
 * @param block Pointer to data buffer
 * @param len Size of data in bytes
 * @return 0 on success, -1 on failure
 */
int os_store(char* name, void* block, size_t len);

/**
 * @brief Retrieve a previously stored object
 *
 * Retrieves the object with the given name from the server.
 * Memory is allocated for the returned data; caller must free it.
 *
 * @param name Object name to retrieve
 * @return Pointer to newly allocated buffer containing the data, or NULL on failure
 * @note Caller is responsible for freeing the returned pointer
 */
void* os_retrieve(char* name);

/**
 * @brief Delete an object from the store
 *
 * Removes the object with the specified name from the server's storage.
 *
 * @param name Object name to delete
 * @return 0 on success, -1 on failure
 */
int os_delete(char* name);

/**
 * @brief Disconnect from the object store
 *
 * Sends a LEAVE request and closes the connection to the server.
 * Should be called before application exit.
 *
 * @return 0 on success, -1 on failure
 */
int os_disconnect();

#endif