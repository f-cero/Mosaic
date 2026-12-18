# 30 — Release model: open hardware, no manufacturer, no storefront (yet)

**Status:** 2026-12-18. This document settles the question that `docs/29` was
answering wrong: *who is the responsible party, and when does regulation
actually attach?*

**Answer: nobody, and not yet.** The project ships design files, not devices.

---

## 1 · What is actually being released

| Artifact | Released how | Regulated? |
|---|---|---|
| Gerbers, schematic, netlist, BOM, CPL | public repo, Apache-2.0 | **No** |
| Firmware source | public repo | **No** |
| Mechanical CAD, shell, panel drawings | public repo | **No** |
| Ten assembled boards | built by the author, kept or given away | **No** |
| A future storefront: P4 chips, cartridge PCBs, slots | sold as **components** | **depends on the component** |

The line that matters is in 47 CFR 2.803(a), verbatim:

> "Marketing, as used in this section, includes sale or lease, or offering for
> sale or lease, including advertising for sale or lease, or importation,
> shipment, or distribution for the purpose of selling or leasing or offering
> for sale or lease."

Publishing files is not any of those things. There is no sale, no offer, no
distribution *for the purpose of* selling. **A repository is not a market.**

## 2 · The ten boards

Ten is over 15.23(a)'s five-unit limit, and that is fine, because 15.23 is an
exemption *from* an obligation that only exists once you market. It is not a
licence to build components. The three prongs are joined by "and":

> "Equipment authorization is not required for devices that are **not marketed**,
> are **not constructed from a kit**, **and** are built in **quantities of five
> or less for personal use**."

Read as a whole, 15.23 is a safe harbour for someone who distributes a handful
of personal builds. It has nothing to say about someone who keeps the boards.
Ten spares for DOA headroom, never offered for sale, need no authorisation
because **no marketing event has occurred** — not because they fit under a
five-unit cap.

The practical consequence: there is nothing to file, nothing to test, nothing to
budget. If one of the ten is handed to a friend as a gift, that is still not
"sale or lease, or offering for sale or lease." A publicly advertised giveaway
is the one shape worth avoiding, because "distribution" starts to look like it
was *for the purpose of* something.

**Nothing about the ten-unit build changes. The $520.88 stands, and compliance
is $0.**

None of §3 is legal advice. It is a reading of the regulator's text and the SIG's
published policy, which is enough to decide what to put in a menu and not enough to
open a storefront on.

## 3 · The Bluetooth question

### 3.1 What the SIG actually enforces

The Bluetooth SIG's two instruments are a **Patent/Copyright License Agreement**
and a **Trademark License Agreement**. Everything they do runs through one of
them:

- **Trademark:** the words "Bluetooth", the rune logo, the word mark. This is
  their enforcement lever, and it is the one that has been litigated (the car
  head-unit case, where the court held that embedding an already-certified
  module is fine **provided the seller adequately discloses** how the trademarked
  product was incorporated).
- **Patents:** the PCLA grants members the patent licences needed to build
  "Compliant Portions". Without membership you have no grant from them.

Their public position is unambiguous
([bluetooth.com](https://www.bluetooth.com/develop-with-bluetooth/qualification-listing/)):

> "ALL Bluetooth® Products must be qualified… on or before the date that you
> begin to sell or distribute the product."
> "Your supplier or other member companies cannot qualify your products on your
> behalf."

### 3.2 Why "don't name it, call it IO83" does not work

Three separate problems, in ascending order of seriousness:

**It doesn't buy silence on patents.** Concealing the technology removes the
trademark hook. It leaves the patent hook exactly where it was. If anything it
makes the position worse: an unnamed transport that is in fact a Bluetooth stack
is the one configuration where you cannot argue you believed you were outside the
spec.

**You are probably already covered, and the trick forfeits that.** The
ESP32-S3-WROOM-1 is a qualified component carrying Espressif's own Bluetooth
implementation and its modular FCC grant. Under patent exhaustion — *Quanta v.
LG*, 553 U.S. 617 — a licensed component sold into a product does not need a
second licence for the enclosing product. The useful version of this argument is
"this product contains a certified radio module"; the IO83 version throws that
away by pretending the module's radio is something else.

**The $12,000 is a qualification fee, not a punishment.** It is charged for
listing a product *under your name* so that name can carry the mark. A DIY
project that names nothing, sells nothing, and distributes nothing has no
listing to make. The fee is not a toll on the act of transmitting.

### 3.3 The word itself: mark use versus descriptive use

The line that decides this is **not** hardware versus software, and not "on the
box versus in the code". It is whether the word is doing **trademark work** —
telling a buyer where the goods come from — or **descriptive work** — naming the
technology. Trademark law protects only the first, and the SIG's published policy
is built on the same line. From
[bluetooth.com](https://www.bluetooth.com/develop-with-bluetooth/marketing-branding/),
verbatim:

> "For a company to use the trademarks, two things must happen: 1. A company must
> be a member of the Bluetooth SIG 2. The goods offered must have completed the
> Bluetooth Qualification Process under the member company's account that is
> **marketing and selling** the product"

Every clause there is about marketing and selling. Nothing in it reaches a
repository, a schematic, or a build you keep.

| Where the word appears | What it is doing | Risk |
|---|---|---|
| `esp_bt_*`, `bluetooth.c`, `// BLE transport` | naming the API being called | **none** — descriptive, not in commerce |
| README: "uses the ESP32-S3's 2.4 GHz radio" | describing the silicon | none |
| README: "Bluetooth LE transport, untested" | describing compatibility | **very low** — nominative-fair-use territory |
| Firmware settings row labelled "Bluetooth" | naming the radio to its user | **low** — it is on the goods, but it describes, it does not brand. BlueZ, every Linux distro and most SBC images ship exactly this |
| "ESPER — now with Bluetooth!" / logo / product name | branding the product with the mark | **high** — this is precisely what membership + qualification license |
| Retail box, storefront listing title | same | **high** |

So the position "have the feature, never put the mark on the device, keep the
name" is **defensible** — more permissive than the previous revision of this
document implied. Naming the technology inside a source tree is not a trademark
use at all; you have to call the Espressif API something, and the accurate name is
the name on the tin. A settings row is descriptive.

What you must not do is put the word in a **product name, a logo, a box, or a
storefront title**, because that is the one use where it identifies origin.

### 3.3.1 Why there is no "tissue" for this

The Kleenex analogy runs the wrong way. "Kleenex" is *still a live mark*;
Kimberly-Clark never lost it, and "facial tissue" is the generic term they never
owned. The marks that did go generic — aspirin, escalator, thermos, trampoline,
cellophane — were **stripped by courts** after the owners spent decades failing to
stop people using them as common nouns [genericide doctrine: the mark is lost when
the *primary significance* to the public becomes the product itself, not its
source]. Genericness is a judicial finding about public understanding. It is not a
lane you can adopt by using a word loosely, one project cannot produce it, and the
SIG's brand-enforcement program exists to prevent the drift that would.

So there is no unowned everyday noun for it. What does exist is a neutral
*standards designation*: **IEEE 802.15.1** is the IEEE number for the Bluetooth
air interface, ratified as IEEE 802.15.1-2002 and derived from the SIG's
specification; it appears in NIST guidance and academic literature. IEEE owns a
number, not a mark, so "802.15.1" is genuinely unencumbered — and completely
unreadable to a user, which is why nobody puts it on a menu.

### 3.4 What the firmware should do: ship transports, not a headline feature

The console does not need Bluetooth. Nothing in the feature set requires it:
no phone app, no wireless controllers (buttons are on the membrane, wheels are
wired encoders), no audio sink. The two things people reach for Bluetooth to do
here are already solved:

| Need | Bluetooth | What this design should ship |
|---|---|---|
| Console-to-console link | BLE central/peripheral, pairing | **ESP-NOW** — Espressif's peer-to-peer protocol over the same 2.4 GHz PHY, no router, no pairing, no AP, no fee |
| Cart / peripheral data | BLE GATT | **E22-900M22S** at 868/915 MHz, or the wired cart slot |
| Dev / flashing | BLE serial | **USB-C**, already on the board |
| Audio out | A2DP | 3.5 mm jack, already on the board |

So the firmware should expose one **transport interface** and implement only
what it can ship cleanly:

```
link_open(transport, peer)   transport ∈ { espnow, lora, usb_serial }
```

Four consequences, all good:

1. **No SIG relationship of any kind.** No membership, no qualification, no fee,
   no disclosure obligation.
2. **Zero BOM change.** ESP-NOW rides the Wi-Fi radio already in the S3. The
   LoRa path already exists for carts.
3. **It is the open-source-correct structure.** If someone in the community wants
   a Bluetooth transport, they implement it against the link interface and take on
   their own licensing question — which is none for a private build, and membership
   plus qualification for a storefront. The project documents that fork in the road
   without walking down it. It may name the technology accurately in the code, in
   the transport list and in a settings row; what it must not do is put the word in
   a product name, a logo or a storefront title.
4. **ESP-NOW is better for this use case anyway.** No pairing UX on a device with
   fifteen buttons and no keyboard, ~250-byte frames that suit game state, and
   peer-to-peer without an access point.

**Same rule for Wi-Fi.** "Wi-Fi" is the Wi-Fi Alliance's mark. The device can
speak 802.11 and run ESP-NOW; the docs should say "2.4 GHz", "802.11", or "the
2.4 GHz PHY", and not print a certification claim the project has not made.

### 3.5 What this costs

Nothing. The S3 stays `ESP32-S3-WROOM-1-N16R8` — the PCB-antenna variant, which
is the one whose grant covers it as a component. Dropping the Bluetooth feature
removes a licence, a fee, a pairing UX and a binary blob, and removes nothing
from the product.

## 4 · When the storefront changes this

The plan is to sell **components**, and components are a different regulatory
animal from finished devices. What that means per item:

| Item | Part 15 status | Why |
|---|---|---|
| ESP32-P4NRW16X chips, cut tape | **not a device** | a bare IC is a component; no radio enabled |
| Cartridge PCB, passive (flash + edge connector) | **not a device** | no intentional radiator, no clock above 9 kHz that matters, sold as a part |
| Console PCB, bare (no parts fitted) | **not a device** | bare board |
| Assembled console board, **with firmware, sold to a buyer** | **device** — needs SDoC + certification | this is where §2.803 marketing attaches |
| Assembled console board sold as an **evaluation kit** | **kit** — the §2.803(d)(2)(iv) route | legal to sell, with the FCC NOTICE text, sales restricted to developers, and the label "For evaluation only; not FCC approved for resale" |
| Cartridge **with a LoRa radio on it** | **device** | an intentional radiator in a product you sell |

Two consequences worth designing for now, while the board is still a draft:

1. **Keep the radio on the console, not on the cartridge.** A passive cart is a
   component; a cart with an E22 on it is a radio device you would have to
   authorise. The cart slot already carries SPI to the console's radio — nothing
   about the design needs a per-cart transmitter.
2. **If assembled boards ever go on sale, sell them as evaluation kits first.**
   The kit route lets a small storefront move real hardware before the
   certification spend, with the exact notice and label the rule requires. That
   is a business question for later; it just needs the board not to be a closed
   box in the meantime.

## 5 · What still has to be true before any of this is orderable

Unchanged by any of the above:

- **Routing.** No traces on the board. `docs/28` §7. This is the gate.
- **12 `tbd` part codes** in `BOM.csv`.
- **P4 availability:** 0 stock, 23-week lead.

The cost model in `docs/29` stands: **$520.88 for ten boards, $52.09 each.**
Compliance is now a line in a future business plan, not a line in this order.
