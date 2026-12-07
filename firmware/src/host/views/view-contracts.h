// What each of the host's views needs of its layout file: the widgets it fills by name and the
// actions on_press may name. The layouts are checked against it when they are read, so a file on
// the card that lacks a widget never reaches its view.
#pragma once
#include "components/slide-reader.h"
#include <stddef.h>

/// Gets what the view of a layout needs of it.
///
/// @param layout  The layout's name, such as "games-view".
/// @return        nullptr for a layout no view takes.
const SlideReader::Contract* viewContract(const char* layout);

/// Gets how many layouts the views take.
size_t viewContractCount();

/// Gets the name of a layout a view takes, in the table's order.
///
/// @return  nullptr past the last.
const char* viewContractLayout(size_t i);
