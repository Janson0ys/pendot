#pragma once

static void turnPages(QWidget *view,const QList<int> &rows){
    Q_UNUSED(rows);
    toast(view->window(),"旋转还没做好");
}
