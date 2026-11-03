#pragma once

/** TX Allowed or Blocked Reasons */
typedef enum {
    SubGhzTxAllowed, /**< TX is allowed with this configuration */
    SubGhzTxBlockedRegionNotProvisioned, /**< Region not provisioned and not bypassed */
    SubGhzTxBlockedRegion, /**< Outside region, needs bypass region */
    SubGhzTxBlockedDefault, /**< Outisde default, needs extended range */
    SubGhzTxUnsupported, /**< No configuration would allow this */
    SubGhzTxBlockedBudget, /**< Airtime budget of the band is used up, wait for it to refill */
    SubGhzTxBlockedExternal, /**< External radio module, receive only */
    SubGhzTxBlockedDynamic, /**< Rolling code protocol, receive only */
    SubGhzTxBlockedEdge, /**< Inside a band, but too close to its edge */
} SubGhzTx;
