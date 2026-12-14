// Aseprite    - Copyright (C) 2001-2015  David Capello
// LibreSprite - Copyright (C) 2021       LibreSprite contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/app.h"
#include "app/commands/command.h"
#include "app/console.h"
#include "app/modules/gui.h"
#include "base/bind.h"
#include "base/log.h"
#include "ui/ui.h"

namespace app {

using namespace ui;

class AboutCommand : public Command {
public:
  AboutCommand();
  Command* clone() const override { return new AboutCommand(*this); }

protected:
  void onExecute(Context* context) override;
};

AboutCommand::AboutCommand()
  : Command("About",
            "About",
            CmdUIOnlyFlag)
{
}

void AboutCommand::onExecute(Context* context)
{
  // Interactive only: the dialog would block headless.
  if (!App::instance()->isGui()) {
    LOG("About: not available in headless mode\n");
    Console console(context);
    console.printf("About: not available in headless mode\n");
    return;
  }

  std::unique_ptr<Window> window(new Window(Window::WithTitleBar, "About " PACKAGE));
  Box* box1 = new Box(VERTICAL);
  Grid* grid = new Grid(2, false);
  Label* title = new Label(PACKAGE_AND_VERSION);
  title->setI18N();
  Label* subtitle = new Label("Pixel art editor with a low-poly 3D modeler");
  subtitle->setI18N();
  Separator* authors_separator1 = new Separator("Author / Autor:", HORIZONTAL | TOP);
  authors_separator1->setI18N();
  Label *author1 = new Label(AUTHOR);
  author1->setI18N();
  Label *author1_desc = new Label("- Creator of Libre 3D Modeler / Criador do Libre 3D Modeler");
  author1_desc->setI18N();
  Separator* base_separator = new Separator("Base project / Projeto base:", HORIZONTAL | TOP);
  base_separator->setI18N();
  Label *base1 = new LinkLabel("https://github.com/LibreSprite/LibreSprite", "LibreSprite contributors");
  Label *base1_desc = new Label("- Collaborators of the LibreSprite base project");
  base1_desc->setI18N();
  Label *base2 = new LinkLabel("http://davidcapello.com/", "David Capello / Ilija Melentijevic");
  Label *base2_desc = new Label("- Original Aseprite base authors");
  base2_desc->setI18N();
  Separator* authors_separator2 = new Separator("", HORIZONTAL);
  authors_separator2->setI18N();
  Label *insp1 = new LinkLabel("https://puszke.itch.io/asepritemodelmaker", "Aseprite Model Maker");
  Label *insp1_desc = new LinkLabel("https://x.com/puck_psx", "- 3D plugin by Puck (inspiration)");
  Label *insp2 = new LinkLabel("https://www.blender.org", "Blender");
  Label *insp2_desc = new Label("- 3D workflow (inspiration)");
  Box* bottom_box1 = new Box(HORIZONTAL);
  Box* bottom_box2 = new Box(HORIZONTAL);
  Box* bottom_box3 = new Box(HORIZONTAL);
  Label* copyright = new Label(COPYRIGHT);
  Label* website = new LinkLabel(WEBSITE);
  Button* close_button = new Button("&Close");
  close_button->setI18N();

  grid->addChildInCell(title, 2, 1, 0);
  grid->addChildInCell(subtitle, 2, 1, 0);
  grid->addChildInCell(authors_separator1, 2, 1, 0);
  grid->addChildInCell(author1, 1, 1, 0);
  grid->addChildInCell(author1_desc, 1, 1, 0);
  grid->addChildInCell(base_separator, 2, 1, 0);
  grid->addChildInCell(base1, 1, 1, 0);
  grid->addChildInCell(base1_desc, 1, 1, 0);
  grid->addChildInCell(base2, 1, 1, 0);
  grid->addChildInCell(base2_desc, 1, 1, 0);
  grid->addChildInCell(insp1, 1, 1, 0);
  grid->addChildInCell(insp1_desc, 1, 1, 0);
  grid->addChildInCell(insp2, 1, 1, 0);
  grid->addChildInCell(insp2_desc, 1, 1, 0);
  grid->addChildInCell(authors_separator2, 2, 1, 0);
  grid->addChildInCell(copyright, 2, 1, 0);
  grid->addChildInCell(website, 2, 1, 0);
  grid->addChildInCell(bottom_box1, 2, 1, 0);

  close_button->setFocusMagnet(true);

  bottom_box2->setExpansive(true);
  bottom_box3->setExpansive(true);

  bottom_box1->addChild(bottom_box2);
  bottom_box1->addChild(close_button);
  bottom_box1->addChild(bottom_box3);

  box1->addChild(grid);
  window->addChild(box1);

  close_button->setBorder(
    gfx::Border(
      close_button->border().left() + 16*guiscale(),
      close_button->border().top(),
      close_button->border().right() + 16*guiscale(),
      close_button->border().bottom()));

  close_button->Click.connect(base::Bind<void>(&Window::closeWindow, window.get(), close_button));

  window->openWindowInForeground();
}

Command* CommandFactory::createAboutCommand()
{
  return new AboutCommand;
}

} // namespace app
