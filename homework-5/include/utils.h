#ifndef UTILS_H
#define UTILS_H

/**
 * @file utils.h
 * @brief Base utils and types for the port simulation
 */

#include <stdbool.h>
#include <stdio.h>

/**
 * @brief Check a condition and report an error if it fails.
 * @param cond Condition to check.
 * @param msg Error message printed to stderr.
 * @param ret Value to return if the condition is false.
 */
#define SOFT_ASSERT(cond, msg, ret)           \
  do                                          \
  {                                           \
    if (!(cond))                              \
    {                                         \
      fprintf(stderr, "failed: %s\n", #cond); \
      fprintf(stderr, "%s\n", (msg));         \
      return (ret);                           \
    }                                         \
  } while (0)

/** @brief Forward declaration of Port */
typedef struct Port Port;

/** @brief Ship types */
typedef enum
{
  SMALL = 0,
  MEDIUM = 1,
  LARGE = 2
} ShipType;

/** @brief Cargo types */
typedef enum
{
  CONTAINER = 0,
  LIQUID = 1
} CargoType;

/** @brief Ship states */
typedef enum
{
  NOT_ARRIVED,                 /**< Has not yet arrived (inactive) */
  QUEUED,                      /**< Waiting for entry tug */
  ENTERING,                    /**< Entering port with tug */
  WAITING_BERTH,               /**< Waiting for a free berth */
  MOORED,                      /**< Standing at the berth, crane is not requested yet */
  WAITING_CRANE_AND_WAREHOUSE, /**< Waiting for crane and warehouse */
  UNLOADING,                   /**< Loading or unloading in progress */
  WAITING_DEPART,              /**< Waiting for departure tug */
  EXITING,                     /**< Exiting port with tug */
  DEPARTED,                    /**< Ship has completed processing and left. */
  UNMOORING,                   /**< Releasing a berth to wait inside the port. */
  WAITING_WAREHOUSE            /**< Waiting without holding berth or equipment. */
} ShipState;

#endif
