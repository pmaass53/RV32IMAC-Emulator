#include <wx/wx.h>

// 1. Define the Main Window Frame Class
class MyFrame : public wxFrame {
public:
    MyFrame() : wxFrame(nullptr, wxID_ANY, "wxWidgets Wizard Element Demo", wxDefaultPosition, wxSize(400, 250)) {
        
        // Panels act as the container surface for widgets to ensure correct background coloring
        wxPanel* panel = new wxPanel(this, wxID_ANY);

        // A Sizer automatically manages the position and sizing of components vertically
        wxBoxSizer* mainSizer = new wxBoxSizer(wxVERTICAL);

        // --- Element 1: Plain Text (Label) ---
        // wxStaticText is used for static text readouts
        m_staticText = new wxStaticText(panel, wxID_ANY, "Please enter your configuration value below:");
        // Add to sizer with 10px margin around all sides
        mainSizer->Add(m_staticText, 0, wxALL | wxEXPAND, 10);

        // --- Element 2: Text Input Box ---
        // wxTextCtrl creates an input box where users can type
        m_textInput = new wxTextCtrl(panel, wxID_ANY, "Placeholder Text");
        mainSizer->Add(m_textInput, 0, wxALL | wxEXPAND, 10);

        // --- Element 3: The Interactive Button ---
        // wxButton defines the clickable UI button element
        m_actionButton = new wxButton(panel, wxID_ANY, "Process Input Data");
        mainSizer->Add(m_actionButton, 0, wxALL | wxALIGN_CENTER_HORIZONTAL, 10);

        // Inform the panel to layout components according to our structural rules
        panel->SetSizer(mainSizer);

        // --- Event Binding ---
        // Connect the button click event to our placeholder handler function
        m_actionButton->Bind(wxEVT_BUTTON, &MyFrame::OnButtonClicked, this);
        
        // Centers the window frame directly in the middle of your screen
        Center();
    }

private:
    // --- The Placeholder Function (Event Handler) ---
    void OnButtonClicked(wxCommandEvent& event) {
        // Read the string value directly from our text input control
        wxString userInputValue = m_textInput->GetValue();

        // Check if the input box is empty
        if (userInputValue.IsEmpty()) {
            wxMessageBox("You must type something inside the input box first!", "Input Missing", wxOK | wxICON_WARNING);
            return;
        }

        // Placeholder logic: Displaying the read value back to the developer/user
        wxString message = wxString::Format("Placeholder Function Activated!\n\nSuccessfully captured value:\n\"%s\"", userInputValue);
        wxMessageBox(message, "Success!", wxOK | wxICON_INFORMATION);
    }

    // Pointer references to elements we need to read or alter later
    wxStaticText* m_staticText;
    wxTextCtrl*   m_textInput;
    wxButton*     m_actionButton;
};

// 2. Define the Core Core Application Setup
class MyApp : public wxApp {
public:
    virtual bool OnInit() override {
        // Instantiate and open our window frame layout 
        MyFrame* frame = new MyFrame();
        frame->Show(true);
        return true;
    }
};

// This macro handles creating the hidden int main() boilerplate under the hood
wxIMPLEMENT_APP(MyApp);
